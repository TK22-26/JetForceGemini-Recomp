"""Recognize counted integer loops over one cached N64 memory stream.

Only an exact match between the instruction word and the emitted C operation
may take the grouped path. The original labeled instructions remain callable
on every rejected cache access, device deadline, or alternate entry.
"""
from dataclasses import dataclass
import re


@dataclass(frozen=True)
class Operation:
    pc: int
    word: int
    body: str
    destination: int | None
    source: int
    target: int
    opcode: int
    immediate: int
    width: int
    store: bool


@dataclass(frozen=True)
class Loop:
    label: str
    pc: int
    instructions: int
    last_word: int
    stream: int
    stride: int
    remaining: str
    valid_range: str
    accesses: tuple[int, ...]
    bodies: tuple[str, ...]


def operand(index):
    return f'ctx->r{index}' if index else '0'


def canonical(body):
    # The compiler prints displacements in hexadecimal and shift counts in decimal.
    body = re.sub(r'(?i)\b0x[0-9a-f]+\b', lambda m: str(int(m[0], 16)), body)
    return ''.join(body.split())


def classify_operation(pc, word, metadata, body):
    op, rs, rt, rd = word >> 26, word >> 21 & 31, word >> 16 & 31, word >> 11 & 31
    func, shift = word & 63, word >> 6 & 31
    imm = (word + 0x8000) % 0x10000 - 0x8000
    x, y = operand(rs), operand(rt)
    if metadata & 0x7f0f00:
        return None
    loads = {0x20: ('MEM_B', 1), 0x21: ('MEM_H', 2), 0x23: ('MEM_W', 4),
             0x24: ('MEM_BU', 1), 0x25: ('MEM_HU', 2)}
    stores = {0x28: ('MEM_B', 1), 0x29: ('MEM_H', 2), 0x2b: ('MEM_W', 4)}
    destination, width, kind = rt, 0, 0
    if op in loads:
        macro, width = loads[op]
        kind = 1
        expression = f'{macro}({x},{imm})'
    elif op in stores:
        macro, width = stores[op]
        kind, destination = 2, None
        expected = f'{macro}({imm},{x})=(int{width*8}_t)({y});'
    elif op in (9, 12, 13):
        expression = (f'ADD32({x},{imm})' if op == 9 else
                      f'{x}{"&" if op == 12 else "|"}{word & 0xffff}')
    elif op == 0:
        destination = rd
        if func in (33, 35):
            expression = f'{"ADD32" if func == 33 else "SUB32"}({x},{y})'
        elif func in (36, 37):
            expression = f'{x}{"&" if func == 36 else "|"}{y}'
        elif func in (2, 3):
            expression = f'S32({"U32" if func == 2 else "SIGNED"}({y})>>{shift})'
        else:
            return None
    else:
        return None
    if (metadata >> 12) & 3 != kind or destination == 0:
        return None
    if destination is not None:
        expected = f'{operand(destination)}=U64({expression});'
    if canonical(body) != expected:
        return None
    return Operation(pc, word, body, destination, rs, rt, op, imm, width, kind == 2)


def decode_loop(tail, entry, comments, hook):
    starts = list(comments.finditer(tail))
    if not 5 <= len(starts) <= 64 or tail[:starts[0].start()].strip():
        return None
    operations = []
    for i, row in enumerate(starts):
        end = starts[i + 1].start() if i + 1 < len(starts) else len(tail)
        contents = tail[row.end():end].lstrip()
        parsed = hook.match(contents)
        if not parsed:
            return None
        metadata, pc, word = (int(field, 16) for field in parsed.groups())
        if pc != entry + 4 * i or pc != int(row[2], 16):
            return None
        body = contents[parsed.end():].strip()
        if i == len(starts) - 2:
            # BNE's target is relative to its delay slot. The copied body only
            # covers taken edges. The last untaken edge retains its original hooks.
            counter, limit = word >> 21 & 31, word >> 16 & 31
            condition = f'if({operand(counter)}!={operand(limit)}){{'
            if (word >> 26 != 5 or (word & 0xffff) != ((1 - len(starts)) & 0xffff)
                    or metadata & 0x7f3f00 != 0x400 or canonical(body) != condition):
                return None
        else:
            instruction = classify_operation(pc, word, metadata, body)
            if instruction is None:
                return None
            operations.append(instruction)
    return operations, counter, limit


def induction(operations, register):
    writes = [(i, op) for i, op in enumerate(operations) if op.destination == register]
    if len(writes) == 1:
        index, update = writes[0]
        if update.opcode == 9 and update.source == register:
            return index, update.immediate
    return -1, 0


def plan_loop(label, pc, operations, counter, limit):
    memory = [(i, op) for i, op in enumerate(operations) if op.width]
    if not memory or len(memory) > 20:
        return None
    stream = memory[0][1].source
    advance, stride = induction(operations, stream)
    if not stream or stride not in (1, 2, 4, 8, 16):
        return None
    accesses = []
    for index, op in memory:
        offset = op.immediate + (stride if index > advance else 0)
        if op.source != stream or stride % op.width or not -32768 <= offset <= 32767:
            return None
        accesses.append(((offset & 0xffff) << 16) | (16 if op.store else 0) | op.width)
    valid_range = ''
    if counter == stream and limit and advance < len(operations) - 1:
        if any(op.destination == limit for op in operations):
            return None
        delta = f'({operand(limit)} - {operand(stream)})'
        remaining = f'({delta} / {stride}U - 1U)'
        valid_range = f'{operand(limit)} > {operand(stream)} && {delta} % {stride}U == 0U'
    elif counter and not limit and stream != counter:
        decrement, step = induction(operations, counter)
        if step != -1:
            return None
        remaining = operand(counter)
        if decrement < len(operations) - 1:
            remaining = f'({remaining} - 1U)'
    else:
        return None
    return Loop(label, pc, len(operations) + 1, operations[-1].word, stream, stride,
                remaining, valid_range, tuple(accesses), tuple(op.body for op in operations))


def find_loops(source, comments, hook):
    labels = {m[1]: m for m in re.finditer(r'(?m)^(L_[0-9a-fA-F]{8}):[ \t]*\n', source)}
    plans = {}
    for edge in re.finditer(r'(?m)^[ \t]*goto (L_[0-9a-fA-F]{8});', source):
        label = labels.get(edge[1])
        if not label or edge[1] in plans or not 0 < edge.start() - label.end() <= 13000:
            continue
        tail = source[label.end():edge.start()]
        if re.search(r'(?m)^[ \t]*[A-Za-z_]\w*:', tail):
            continue
        pc = int(edge[1][2:], 16)
        decoded = decode_loop(tail, pc, comments, hook)
        if decoded:
            plan = plan_loop(edge[1], pc, *decoded)
            if plan:
                plans[edge[1]] = plan
    return list(plans.values())


def emit_loop(plan):
    words = ', '.join(f'0x{x:08x}U' for x in plan.accesses)
    call = (f'jfg_phase9_cached_integer_loop(0x{plan.pc:08x}U, {plan.instructions}U, '
            f'0x{plan.last_word:08x}U, {operand(plan.stream)}, {plan.stride}U, '
            f'{plan.remaining}, accesses, {len(plan.accesses)}U, ctx)')
    if plan.valid_range:
        call = f'({plan.valid_range}) ? {call} : 0U'
    return ('    { /* JFG_CACHED_INTEGER_LOOP */\n'
            f'        static const unsigned accesses[] = {{{words}}};\n'
            f'        unsigned iterations = {call};\n'
            '        if (iterations) {\n'
            '            do {\n'
            + ''.join(f'                {op}\n' for op in plan.bodies)
            + '            } while (--iterations);\n'
            f'            goto {plan.label};\n'
            '        }\n    }\n')


def rewrite_loops(source, normalized, comments, hook):
    plans = find_loops(source, comments, hook)
    if not plans:
        return normalized, 0
    for plan in reversed(plans):
        label = plan.label + ':\n'
        if normalized.count(label) != 1:
            raise ValueError('Ambiguous generated loop label')
        start = normalized.index(label) + len(label)
        normalized = normalized[:start] + emit_loop(plan) + normalized[start:]
    declaration = ('#include <stdint.h>\n'
                   'extern unsigned jfg_phase9_cached_integer_loop(unsigned, unsigned, unsigned, uint64_t, '
                   'unsigned, uint64_t, const unsigned*, unsigned, void*);\n')
    return declaration + normalized, len(plans)
