"""ROM-free integration checks for actual Windows faults and live freeze capture."""

# Support direct execution from any working directory after domain organization.
if __package__ in (None, ""):
    import sys as _sys
    from pathlib import Path as _Path
    _sys.path.insert(0, str(_Path(__file__).resolve().parents[2]))
    __package__ = "scripts"

import argparse
import ctypes
from ctypes import wintypes
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time

def wer_checks(args):
    """Fast-fail capture through Windows Error Reporting, without a debugger: the fixture's
    wer-* parent lists the module for this user (HKCU) and starts a child that registers it."""
    import winreg
    module=args.wer.resolve();fixture=args.fixture.resolve()
    assert module.parent==fixture.parent==args.capture.resolve().parent,'module, helper and fixture must share a folder'
    key_path=r'Software\Microsoft\Windows\Windows Error Reporting\RuntimeExceptionHelperModules'
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER,key_path) as key:
            listed_before=winreg.QueryValueEx(key,str(module))[1]==winreg.REG_DWORD
    except OSError:
        listed_before=False
    try:
        with tempfile.TemporaryDirectory(prefix='jfg-support-wer-') as temporary:
            root=Path(temporary)
            for mode in ('fastfail','thread-fastfail','abort'):
                folder=root/mode;folder.mkdir()
                env=dict(os.environ,JFG_SUPPORT_LOG=str(folder/'native.log'))
                env.pop('JFG_SUPPORT_WER',None)
                result=subprocess.run([str(fixture),'wer-'+mode],env=env,timeout=60,capture_output=True)
                assert result.returncode&0xffffffff==0xc0000409,(mode,result)
                report=folder/'crash.log';deadline=time.monotonic()+15
                while time.monotonic()<deadline and not (report.exists() and 'capture=' in report.read_text()):
                    time.sleep(0.2)
                text=report.read_text() if report.exists() else ''
                assert 'capture_source=wer' in text and 'capture=complete' in text and 'fastfail_subcode=7' in text,(mode,text)
                assert text.count('frame=')>=4 and '/jfg-support-fixture.exe/' in text,(mode,text)
                assert str(root) not in text and len(text)<16384,(mode,text)
                events=(folder/'native.log').read_text()
                assert 'capture_monitor=wer\n' in events,(mode,events)
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER,key_path) as key:
                assert winreg.QueryValueEx(key,str(module))==(0,winreg.REG_DWORD)
    finally:
        if not listed_before:
            try:
                with winreg.OpenKey(winreg.HKEY_CURRENT_USER,key_path,0,winreg.KEY_SET_VALUE) as key:
                    winreg.DeleteValue(key,str(module))
            except OSError:
                pass
    print('Windows Error Reporting capture: fast-fail on the main thread, another thread and abort passed')

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--fixture',required=True,type=Path)
    parser.add_argument('--capture',required=True,type=Path)
    parser.add_argument('--wer',type=Path,help='jfg-wer-capture.dll next to the fixture and the capture helper')
    args=parser.parse_args()
    if args.wer:
        wer_checks(args)
    with tempfile.TemporaryDirectory(prefix='jfg-support-fixture-') as temporary:
        root=Path(temporary)
        env=dict(os.environ,JFG_SUPPORT_LOG=str(root/'native.log'))
        crash=subprocess.run([str(args.fixture),'crash'],env=env,timeout=15,capture_output=True)
        assert crash.returncode==17,crash
        log=(root/'crash.log').read_text()
        assert 'native_exception=0xc0000005' in log,log
        frames=[s for s in log.splitlines() if s.startswith('frame=')]
        assert len(frames)>=3,log
        assert any('jfg-support-fixture.exe/' in s for s in frames),log
        assert str(root) not in log and 'capture=complete' in log
        for mode in ('fastfail','abort','terminate','thread-fastfail','crash','handled','normal','hang','retail-heap'):
            folder=root/mode;folder.mkdir()
            result=subprocess.run([str(args.fixture),'parent-'+mode],env=dict(env,JFG_SUPPORT_LOG=str(folder/'native.log')),timeout=18,capture_output=True)
            report=folder/'crash.log'
            if mode in ('handled','normal','hang','retail-heap'):
                assert result.returncode==(4 if mode=='hang' else 0),result
                assert not report.exists(),mode
                continue
            code=0xc0000005 if mode=='crash' else 0xc0000409
            assert result.returncode&0xffffffff==code,(mode,result)
            text=report.read_text();assert 'capture_source=external' in text and 'capture=complete' in text,text
            assert text.count('frame=')>=4 and '/jfg-support-fixture.exe/' in text,text
            if mode!='crash':assert 'fastfail_subcode=7' in text,text
            assert str(root) not in text and len(text)<16384
        # Missing or wedged helpers retain the fault PC and an explicit failure.
        for slow in (False,True):
            folder=root/('slow-helper' if slow else 'missing-helper');folder.mkdir()
            fixture=folder/args.fixture.name;shutil.copy2(args.fixture,fixture)
            if slow:shutil.copy2(args.fixture,folder/'jfg-support-capture.exe')
            started=time.monotonic()
            result=subprocess.run([str(fixture),'parent-fastfail'],env=dict(env,JFG_SUPPORT_LOG=str(folder/'native.log')),timeout=10,capture_output=True)
            assert result.returncode&0xffffffff==0xc0000409,result
            text=(folder/'crash.log').read_text();assert 'capture=failed' in text and 'frame=' in text,text
            assert ('diagnostic=capture-helper-timeout' if slow else 'diagnostic=capture-helper-unavailable') in text,text
            assert time.monotonic()-started<7
        with subprocess.Popen([str(args.fixture),'hang'],env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True) as game:
            try:
                assert game.stdout.readline().strip()=='alive'
                kernel=ctypes.WinDLL('kernel32',use_last_error=True)
                kernel.GetProcessTimes.argtypes=[wintypes.HANDLE]+[ctypes.POINTER(wintypes.FILETIME)]*4
                times=[wintypes.FILETIME() for _ in range(4)]
                assert kernel.GetProcessTimes(int(game._handle),*[ctypes.byref(t) for t in times])
                created=(times[0].dwHighDateTime<<32)|times[0].dwLowDateTime
                result=subprocess.run([str(args.capture),str(game.pid),str(created)],capture_output=True,text=True,timeout=12)
                assert result.returncode==0,result.stdout+result.stderr
                assert 'snapshot=hang-v1' in result.stdout and 'capture=complete' in result.stdout,result.stdout
                assert result.stdout.count('frame=')>=3 and '/jfg-support-fixture.exe/' in result.stdout,result.stdout
                assert 'capture_scope=direct' in result.stdout
                assert len(result.stdout)<65536
                wrong=subprocess.run([str(args.capture),str(game.pid),str(created+1)],capture_output=True,timeout=12)
                assert wrong.returncode==3,wrong
                time.sleep(1.2)
                before=(root/'breadcrumbs.log').read_text()
                time.sleep(1.2)
                after=(root/'breadcrumbs.log').read_text()
                assert before!=after,'Process stopped making progress after capture'
                assert re.fullmatch(r'(breadcrumb=\d+/\d+/\d+/\d+\n)+',after)
                (args.capture.parent/'support-fixture-hang.log').write_text(result.stdout)
                (args.capture.parent/'support-fixture-crash.log').write_text(log)
            finally:
                game.terminate();game.wait(timeout=10)
    print('Windows support capture: fault context, multiple frames, hang snapshot, identity rejection, continued progress passed')

if __name__=='__main__':main()
