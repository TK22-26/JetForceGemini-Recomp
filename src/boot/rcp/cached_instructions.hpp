#pragma once
#include <cstdint>
#include "register_fetches.hpp"
namespace jfg::boot {
// The source compiler emits only independent effective addresses and ordinary
// non-trapping operations within one instruction-cache line. Charge identical
// cache accesses together only when no device event can interrupt the block.
inline bool account_cached_instructions(JfgOriginalTimingFast& s,const recomp_context& cpu,
    unsigned pc,unsigned count,unsigned last_word,unsigned arithmetic_cycles,bool cop1,
    const std::uint64_t* addresses,const unsigned char* accesses,unsigned memory_count) {
    if (!s.play_mode || s.diagnostic_host_clock || !s.execution_fast_profile_ready ||
        s.guest_eret_boundary || s.execution_fast_revision!=*s.io_revision ||
        ((cpu.status_reg&7U)==1U && (s.execution_fast_pending&cpu.status_reg&0xff00U)) ||
        (cop1 && !(cpu.status_reg&0x20000000U)) || count<4 || count>8 ||
        (pc&3U) || (pc&31U)+count*4U>32U || arithmetic_cycles>127U*count ||
        memory_count>count || (memory_count && (!addresses || !accesses))) return false;
    const bool relocated=pc>=0x100000U && pc<0x10000000U;
    const unsigned translated=jfg_clock_translate(&s,s.rdram,pc,nullptr);
    if ((relocated && (translated<0x80000000U ||
        std::uint64_t(translated-0x80000000U)+count*4U>s.timing_rdram_size)) ||
        (translated&31U)+count*4U>32U) return false;
    for (unsigned i=0;i<memory_count;++i) {
        const bool write=(accesses[i]&16U)!=0;
        const unsigned width=accesses[i]&15U;
        if (accesses[i]>24U || !jfg_native_timing_span_ram(addresses[i],width) ||
            (relocated && write)) return false;
    }
    const unsigned physical=translated&0x1fffffffU,tag=physical&~0xfffU;
    auto& line=s.instruction_cache[(physical>>5)&511U];
    const bool miss=!line.valid || line.tag!=tag;
    const unsigned fetch=count+(miss?47U:0U);
    const std::uint64_t maximum=fetch+arithmetic_cycles+memory_count*80U+s.diagnostic_cpu_half_tick;
    if (s.execution_fast_deadline<=s.cpu_count ||
        s.execution_fast_deadline-s.cpu_count<=maximum/2U) return false;
    s.cache_counters[0]+=count;
    s.cache_counters[1]+=count-unsigned(miss);
    if (miss) {
        ++s.cache_counters[2];
        if (auto* bank=jfg_clock_bank(&s,physical)) ++bank->instruction_fill;
        line.valid=1;line.tag=tag;
    }
    unsigned cost=fetch+arithmetic_cycles;
    for (unsigned i=0;i<memory_count;++i)
        cost+=jfg_clock_data(&s,unsigned(addresses[i]),(accesses[i]&16U)!=0U);
    s.cache_counters[10]+=cost;
    const std::uint64_t ticks=cost+s.diagnostic_cpu_half_tick;
    s.cpu_count+=ticks/2U;s.diagnostic_cpu_half_tick=ticks%2U;
    s.observed_guest_instructions+=count;s.execution_fast_hits+=count;
    *s.io_guest_count=s.cpu_count;
    s.guest_last_pc=pc+4U*(count-1U);s.guest_last_word=last_word;
    s.guest_previous_branch=s.guest_previous_delay=false;
    return true;
}
}
