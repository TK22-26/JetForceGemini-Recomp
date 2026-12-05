#include "jfg/boot/vi_device_clock.hpp"
#include "guest_memory.hpp"
#include "jfg/renderer/presentation_cadence.hpp"
#include <cstdlib>
#include <iostream>
using namespace jfg::boot;
static void check(bool ok,const char* text) { if(!ok){std::cerr<<text<<'\n';std::exit(1);} }
static ViDeviceClock configured(DeviceClocks clocks, unsigned vertical,unsigned hsync,unsigned leap) {
  ViDeviceClock vi;check(vi.initialize(clocks,0,false),"initialize clocks");
  check(!vi.deadline(),"inactive VI has no invented retraces");
  check(vi.write(0,2,0)&&vi.write(0x0c,2,0)&&vi.write(0x20,leap,0)&&vi.write(0x1c,hsync,0)&&vi.write(0x18,vertical,0),"program VI");
  return vi;
}
int main() {
  // One host stall can span many electrical retraces and still deliver a
  // single pending interrupt. Keep the event ordinal paired with the Count
  // originally scheduled, even when VI_CURRENT has already advanced the scan.
  {
    using jfg::boot::native::detail::MmioTrace;
    MmioTrace bus;
    bus.vi_clock = configured(kNtscDeviceClocks, 525, 3093, 0x0c150c15);
    bus.schedule_vi_interrupt();
    const auto stamp = [&bus]() -> jfg::PresentationFieldTime {
      return {bus.next_vi_event, bus.vi_next, bus.vi_clock.clocks().count_hz};
    };
    const auto first = stamp();
    auto future = bus.vi_clock;
    for (unsigned i = 0; i < 15; ++i) {
      const auto edge = future.deadline();
      check(edge && future.advance(*edge), "advance to a real scan interrupt");
    }
    const auto following = future.deadline();
    check(following && bus.vi_clock.current(*following - 1U).has_value(),
          "read the beam after fifteen electrical interrupts");
    const auto pending = stamp();
    check(pending.field == first.field && pending.count == first.count,
          "the pending dispatch retains its original field and deadline");
    bus.schedule_vi_interrupt();
    const auto resumed = stamp();
    const auto stale = jfg::PresentationInterval::between(1U, 60U, pending, resumed);
    check(resumed.field - pending.field == 15U && !stale.count_frequency,
          "an overdue dispatch cannot spend fifteen fields on one game tick");
    check(bus.vi_clock.advance(resumed.count), "deliver the resumed interrupt");
    bus.schedule_vi_interrupt();
    const auto next = stamp();
    const auto normal = jfg::PresentationInterval::between(1U, 60U, resumed, next);
    check(normal.count_frequency == kNtscDeviceClocks.count_hz &&
          normal.elapsed_cycles == next.count - resumed.count,
          "the following on-time tick immediately resumes measured timing");
  }
  {
    auto field = configured(kNtscDeviceClocks, 524U, 3093U, 0x0c150c15U);
    check(!field.first_visible_line_in_field(), "blank display has no active line");
    check(field.write(0x24, 0x006c02ecU, 0) && field.write(0x28, 0x00330300U, 0),
          "program visible display region");
    const auto irq = field.deadline();
    const auto start = field.first_visible_line_in_field();
    check(start && irq && *start > *irq && field.deadline() == irq, "observer leaves interrupt intact");
    check(field.scanout_at(*start-1)->visible_line_starts == 0 &&
          field.scanout_at(*start)->visible_line_starts == 1, "first fetch uses the original scanline phase");
    check(field.advance(*start) && !field.first_visible_line_in_field(), "active display never forecasts the next field");
  }
  check(clock_milliseconds(kNtscDeviceClocks.count_hz,kNtscDeviceClocks.count_hz)==1000U,
        "NTSC Count owns one-second duration");
  check(clock_milliseconds(kPalDeviceClocks.count_hz,kPalDeviceClocks.count_hz)==1000U,
        "PAL Count owns the same one-second duration");
  check(clock_milliseconds(50,50)==1000U&&clock_milliseconds(60,60)==1000U,
        "historical nominal clocks require their own frequency");
  check(clock_milliseconds(46874999U,46875000U)==999U&&clock_milliseconds(46875001U,46875000U)==1000U,
        "millisecond conversion floors exact Count boundaries");
  constexpr auto maximum=(std::numeric_limits<std::uint64_t>::max)();
  check(clock_milliseconds(maximum,1000U)==maximum,
        "quotient/remainder supports long captures without multiplication overflow");
  check(!clock_milliseconds(maximum,1U)&&!clock_milliseconds(1U,0U)&&!clock_milliseconds(1U,1000000001U),
        "invalid clocks and unrepresentable time fail closed");
  ViDeviceClock absent;check(!absent.current(0)&&!absent.write(0x18,525,0),"missing clocks reject use");
  auto ntsc=configured(kNtscDeviceClocks,525,3093,0x0c150c15);
  const auto first=*ntsc.deadline();check(first==2979,"first coincidence uses physical line clock");
  check(ntsc.advance(first-1)&&!ntsc.interrupt(),"interrupt cannot arrive early");
  check(ntsc.current(first)==2U&&ntsc.interrupt(),"current line and interrupt share one phase");
  check(ntsc.write(0x10,0,first)&&!ntsc.interrupt(),"write current acknowledges interrupt");
  std::uint64_t last=first;
  for(unsigned i=0;i<100;++i) {last=*ntsc.deadline();check(ntsc.advance(last),"advance NTSC");check(ntsc.write(0x10,0,last),"ack NTSC");}
  // 263 lines/field; line 1 replaces 3094 clocks with the 3093-clock leap.
  check(last==(3094ULL+100ULL*813721ULL)*46875000ULL/48681812ULL,"fraction carries across one hundred fields");
  // The physical NTSC-U control starts at halfline 12, then watches 41.67 ms.
  auto video=configured(kNtscDeviceClocks,525,3093,0x0c150c15);
  const auto start=(5ULL*3094+3093)*46875000/48681812;
  check(video.current(start)==12U && video.write(0x10,0,start),"acknowledge the preceding VI interrupt");
  auto forecast_vi = video;
  check(forecast_vi.write(8, 320, start) && forecast_vi.write(0x24, 0x006c02ec, start) &&
        forecast_vi.write(0x28, 0x00330195, start) && forecast_vi.write(0x30, 0x200, start) &&
        forecast_vi.write(0x34, 0x555, start), "program the observed scanout window");
  auto sampled = forecast_vi.scanout_at(start + 98304);
  auto earlier = forecast_vi.scanout_at(start + 73728);
  check(earlier && sampled && sampled->source_read_beats > earlier->source_read_beats &&
        forecast_vi.source_beats_between(start + 73728, start + 98304) ==
            sampled->source_read_beats - earlier->source_read_beats &&
        forecast_vi.source_beats_between(start, start + 24576) == 0 &&
        !forecast_vi.source_beats_between(start + 98304, start) && forecast_vi.current(start) == 12U,
        "forecast the selected interval without advancing the live VI");
  auto blank=video;
  const auto end=start+1953125;
  check(blank.write(0,0,start) && !blank.deadline(),"cleared VI_CONTROL suspends coincidence");
  const unsigned times[]={46875,515625,984375,1453125},lines[]={42,358,146,460};
  for(unsigned i=0;i<4;++i)
    check(blank.current(start+times[i])==0U && video.current(start+times[i])==lines[i],
          "match the enabled and blank console scanline samples");
  check(blank.advance(end) && !blank.interrupt() && blank.events()==1 &&
        video.advance(end) && video.events()==3,"only enabled output crosses two more coincidences");
  check(blank.write(0,0x13016,end) && blank.deadline().has_value(),"re-enable the video clock");
  const auto restart=*blank.deadline();
  check(restart>=end+2979 && restart<=end+2980 && blank.current(restart)==2U &&
        blank.interrupt(),"restart at line two after one NTSC scanline");
  auto pal=configured(kPalDeviceClocks,625,(21U<<16U)|3177U,0x0c6f0c6e);
  last=*pal.deadline();check(pal.advance(last),"first PAL coincidence");
  for(unsigned i=0;i<5;++i){last=*pal.deadline();check(pal.advance(last),"PAL leap cycle");}
  // Pattern 10101 selects three 3183 and two 3182 clocks over five fields.
  check(last==(3178ULL+5ULL*312ULL*3178ULL+3ULL*3183ULL+2ULL*3182ULL)*46875000ULL/49656530ULL,"PAL five-field leap pattern");
  check(pal.current(last)==2U,"PAL current line follows PAL clock");
  check(pal.write(0x0c,1000,last)&&!pal.deadline(),"unreachable coincidence has no synthetic interrupt");
  check(pal.write(0x18,0,last)&&pal.current(last)==0U&&!pal.deadline(),"disabled VI stops scan clock");
  check(!pal.advance(last-1),"backwards Count is rejected");
  auto interlaced=configured(kNtscDeviceClocks,524,3093,0x0c150c15);
  auto at=*interlaced.deadline();check(interlaced.advance(at)&&interlaced.current(at)==2U,"first interlaced field");
  at=*interlaced.deadline();check(interlaced.advance(at)&&interlaced.current(at)==1U,"second interlaced coincidence uses field parity");
  check(interlaced.write(0x18,625,at)&&interlaced.write(0x1c,(21U<<16U)|3177U,at),"mode change retains device owner");
  check(interlaced.deadline().has_value(),"mode change reschedules a future coincidence");
  // Equal device clocks give ten Count ticks per line in this fixture.
  auto scan=configured({1000,1000},9,9,0x000a000a);
  check(scan.write(0x00,0x13016,0)&&scan.write(0x04,0x123456,0)&&scan.write(0x08,320,0)&&
        scan.write(0x24,(10U<<16)|100U,0)&&scan.write(0x28,(2U<<16)|8U,0)&&
        scan.write(0x30,512,0)&&scan.write(0x34,1365,0),"configure video window");
  const auto observed=scan.scanout_at(40);
  check(observed && observed->visible_line_starts==3 && observed->origin==0x123456 &&
        observed->source_read_beats==132 && observed->width==320 && observed->x_scale==512 && observed->y_scale==1365,
        "visible half-lines 2, 4 and 6 and original framebuffer registers");
  check(scan.events()==0 && scan.deadline()==10,"sampling preserves IRQ timing");
  check(scan.write(0,0,20) && scan.scanout_at(90)->visible_line_starts==2 &&
        scan.scanout_at(90)->source_read_beats==84,
        "blanking after two visible starts suppresses further reads of the visible window");
  check(scan.current(90)==0U,"cleared VI_CONTROL reads zero at a later beam position");
  check(scan.write(0,3,90) && scan.write(0x24,0,90) && scan.scanout_at(140)->visible_line_starts==2,
        "closed horizontal window suppresses visible starts");
  auto repeated_line = forecast_vi;
  check(repeated_line.write(0x08, 0, start) &&
        repeated_line.source_beats_between(start, start + 98304) ==
            forecast_vi.source_beats_between(start, start + 98304),
        "zero source stride still fetches pixels on the visible scanlines");
  check(repeated_line.write(0x30, 0, start) &&
        repeated_line.source_beats_between(start, start + 98304) == 0,
        "zero horizontal scale removes the measured pixel transfers");
  jfg::boot::ViScanoutCursor cursor;
  const auto compare_window = [&](const auto& device, std::uint64_t start_tick, std::uint64_t end_tick) {
    const auto window = cursor.observe(device, start_tick, end_tick);
    const auto now = device.scanout_at(start_tick);
    const auto future = device.source_beats_between(start_tick, end_tick);
    check(window && now && future && window->current.source_read_beats == now->source_read_beats &&
          window->current.visible_line_starts == now->visible_line_starts && window->next_beats == *future,
          "cached and independent scanout observations agree");
  };
  compare_window(scan,90,120);
  check(scan.write(0x24,(10U<<16)|100U,100),"reopen VI window");
  for (unsigned tick=100;tick<900;tick+=7) compare_window(scan,tick,tick+19);
  compare_window(scan,105,188);
  compare_window(interlaced,at,at+30000);
  check(!cursor.observe(scan,99,110) && !cursor.observe(scan,150,149),"reject elapsed or inverted windows");
  std::cout<<"shared VI clocks passed\n";
}
