"""Targeted GPU TLB invalidation for the ArmSmmu4K kit (from breezeczz/UniXNU-caihong, same SM8650 GPU).

An unmap of whole 2 MiB blocks (TLBIVA) and of 4 KiB / whole 64 KiB runs (TLBIVAL) invalidates only those
addresses. Splits and more than ArmSmmu4KTlbPageLimit operations still invalidate the whole ASID.
Boot argument gpu-range-tlb=0 clears tb710fu_smmu_range_tlb: every unmap then invalidates the ASID.
"""

PROGRAM_PREFIX = '#include <stdint.h>\n'
PROGRAM = {
r"""    if(write32(io,cb+0x7f0,UINT32_MAX,r) || io->barrier(io->cookie))return ArmSmmu4KIoError;
    for(unsigned i=0;i<budget;++i) {
        uint32_t status;++r->poll_reads;
        if(io->read32(io->cookie,cb+0x7f4,&status))return ArmSmmu4KIoError;
        if(!(status&1)) {
            if(io->barrier(io->cookie))return ArmSmmu4KIoError;
            r->tlb_synchronized=1;r->phase=9;return ArmSmmu4KSuccess;
        }
    }
    return ArmSmmu4KTimeout;
}""":
r"""    if(write32(io,cb+0x7f0,UINT32_MAX,r) || io->barrier(io->cookie))return ArmSmmu4KIoError;
    for(unsigned i=0;i<budget;++i) {
        uint32_t status;++r->poll_reads;
        if(io->read32(io->cookie,cb+0x7f4,&status))return ArmSmmu4KIoError;
        if(!(status&1)) {
            if(io->barrier(io->cookie))return ArmSmmu4KIoError;
            r->tlb_synchronized=1;r->phase=9;return ArmSmmu4KSuccess;
        }
    }
    return ArmSmmu4KTimeout;
}
static int tb_tlb_can_l2_block(const ArmSmmu4KRange *r, uint64_t va)
{
    if ((va & UINT64_C(0x1fffff)) != 0) return 0;
    const uint64_t off = va - r->iova;
    if (r->bytes - off < UINT64_C(0x200000)) return 0;
    return ((r->physical + off) & UINT64_C(0x1fffff)) == 0;
}
ArmSmmu4KStatus ArmSmmu4KSyncContextTlbRanges(const ArmSmmu4KIo *io, uint64_t context_offset, unsigned asid,
    const ArmSmmu4KRange *ranges, size_t count, unsigned budget, ArmSmmu4KProgramResult *r)
{
    if (!r) return ArmSmmu4KArgument;
    *r = (ArmSmmu4KProgramResult){0};
    r->must_retain_tables = 1;
    if (!io || !io->write32 || !io->write64 || !io->read32 || !io->barrier || !budget || budget > 1048576 ||
        !context_offset || context_offset > io->register_bytes || io->register_bytes - context_offset < 0x7f8 ||
        !count || !ranges || asid > 0xffff)
        return ArmSmmu4KArgument;
    r->context_offset = context_offset;
    r->tlb_synchronized = 0;
    const size_t cb = (size_t)context_offset;
    if (io->barrier(io->cookie)) return ArmSmmu4KIoError;
    /* L2 2 MiB block unmaps use TLBIVA (+0x600, all-level VA invalidation);
     * L3 leaf unmaps (including whole 64 KiB CONTIG_BIT runs) use per-4K TLBIVAL (+0x620). */
    const uint64_t asid_hi = (uint64_t)asid << 48;
    const uint64_t va_mask = (UINT64_C(1) << 44) - 1;
    for (size_t i = 0; i < count; ++i) {
        if (((ranges[i].iova | ranges[i].bytes) & 4095) || !ranges[i].bytes) return ArmSmmu4KArgument;
        for (uint64_t offset = 0; offset < ranges[i].bytes;) {
            const uint64_t va = ranges[i].iova + offset;
            const uint64_t val = ((va >> 12) & va_mask) | asid_hi;
            if (tb_tlb_can_l2_block(&ranges[i], va)) {
                if (write64(io, cb + 0x600, val, r)) return ArmSmmu4KIoError;
                offset += UINT64_C(0x200000);
            } else {
                if (write64(io, cb + 0x620, val, r)) return ArmSmmu4KIoError;
                offset += 4096;
            }
        }
    }
    if (write32(io, cb + 0x7f0, UINT32_MAX, r) || io->barrier(io->cookie)) return ArmSmmu4KIoError;
    for (unsigned i = 0; i < budget; ++i) {
        uint32_t status; ++r->poll_reads;
        if (io->read32(io->cookie, cb + 0x7f4, &status)) return ArmSmmu4KIoError;
        if (!(status & 1)) {
            if (io->barrier(io->cookie)) return ArmSmmu4KIoError;
            r->tlb_synchronized = 1; r->phase = 9; return ArmSmmu4KSuccess;
        }
    }
    return ArmSmmu4KTimeout;
}""",
}

LIVE_PREFIX = (
    '#include <stdint.h>\n#include "ArmSmmu4KProgram.h"\n'
    'ArmSmmu4KStatus ArmSmmu4KSyncContextTlbRanges(const ArmSmmu4KIo *,uint64_t,unsigned,const ArmSmmu4KRange *,size_t,unsigned,'
    'ArmSmmu4KProgramResult *);\n'
    'volatile uint32_t tb710fu_smmu_range_tlb = 1u;\n'
    '/* [0] 2 MiB maps, [1] 2 MiB unmaps, [2] 64 KiB runs, [3] splits, [4] targeted, [5] whole-ASID invalidations */\n'
    'volatile uint32_t tb710fu_smmu_large_stats[6];\n')
LIVE = {
r"""++r->l2_blocks_mapped;""":
r"""++r->l2_blocks_mapped;__atomic_fetch_add(&tb710fu_smmu_large_stats[0],1u,__ATOMIC_RELAXED);""",
r"""++r->l3_contiguous_runs;""":
r"""{++r->l3_contiguous_runs;__atomic_fetch_add(&tb710fu_smmu_large_stats[2],1u,__ATOMIC_RELAXED);}""",
r"""++r->l2_blocks_split;""":
r"""++r->l2_blocks_split;__atomic_fetch_add(&tb710fu_smmu_large_stats[3],1u,__ATOMIC_RELAXED);""",
r"""    struct leaf_cache cache={0,0};
    for(size_t i=0;i<changed;++i)for(uint64_t offset=0;offset<changes[i].bytes;) {""":
r"""    struct leaf_cache cache={0,0};
    const ArmSmmu4KRange *cached_r0=0;
    for(size_t i=0;i<changed;++i)for(uint64_t offset=0;offset<changes[i].bytes;) {""",
r"""        } else if(!map && !after) {
            volatile uint64_t *l2e=0,*l2t=0;""":
r"""        } else if(!map && !after && !(cache.leaf && cache.block==(va>>21)+1)) {
            volatile uint64_t *l2e=0,*l2t=0;""",
r"""                const ArmSmmu4KRange *r0=find(before,count,va);
                if(!r0)return ArmSmmu4KStateMismatch;
                want=descriptor(r0,va);""":
r"""                const ArmSmmu4KRange *r0=(cached_r0 && va>=cached_r0->iova && va-cached_r0->iova<cached_r0->bytes)?cached_r0:find(before,count,va);
                if(!r0)return ArmSmmu4KStateMismatch;
                cached_r0=r0;
                want=descriptor(r0,va);""",
r"""    for(size_t i=0;i<change_count;++i)for(uint64_t offset=0;offset<changes[i].bytes;offset+=PAGE) {
        uint64_t va=changes[i].iova+offset;
        const ArmSmmu4KRange *old_r=find(before,count,va);
        if(map) {if(old_r)return ArmSmmu4KStateMismatch;}
        else if(!old_r || descriptor_base(old_r,va)!=descriptor_base(&changes[i],va))return ArmSmmu4KStateMismatch;
    }""":
r"""    for(size_t i=0;i<change_count;++i) {
        if(map) {
            if(range_overlaps(before,count,changes[i].iova,changes[i].iova+(changes[i].bytes-1)))
                return ArmSmmu4KStateMismatch;
        } else {
            for(uint64_t offset=0;offset<changes[i].bytes;) {
                const uint64_t va=changes[i].iova+offset;
                const ArmSmmu4KRange *old_r=find(before,count,va);
                if(!old_r || descriptor_base(old_r,va)!=descriptor_base(&changes[i],va))
                    return ArmSmmu4KStateMismatch;
                const uint64_t avail=old_r->bytes-(va-old_r->iova);
                const uint64_t rem=changes[i].bytes-offset;
                offset+=avail<rem?avail:rem;
            }
        }
    }""",
r"""    int unmapped_large=0;""":
r"""    int unmapped_large=0,unmap_l2_fell_through=0;
    size_t tlb_ops=0;""",
r"""            if(!map && l2e && ((*l2e)&3u)==1u) {
                *l2e=0;++r->descriptor_writes;++r->l2_blocks_unmapped;unmapped_large=1;
                if(l2t!=last_l2) {
                    if(last_l2) {if(visibility->publish_table_page(visibility->cookie,last_l2,4096)) {status=ArmSmmu4KIoError;goto poisoned;} ++r->published_pages;}
                    last_l2=l2t;
                }
                offset+=BLOCK_2M;continue;
            }""":
r"""            if(!map && l2e && ((*l2e)&3u)==1u) {
                *l2e=0;++r->descriptor_writes;++r->l2_blocks_unmapped;__atomic_fetch_add(&tb710fu_smmu_large_stats[1],1u,__ATOMIC_RELAXED);++tlb_ops;
                if(l2t!=last_l2) {
                    if(last_l2) {if(visibility->publish_table_page(visibility->cookie,last_l2,4096)) {status=ArmSmmu4KIoError;goto poisoned;} ++r->published_pages;}
                    last_l2=l2t;
                }
                offset+=BLOCK_2M;continue;
            }
            if(!map)unmap_l2_fell_through=1;""",
r"""        } else {
            const uint64_t prev=*entry;
            *entry=0;++r->descriptor_writes;
            if(prev&CONTIG_BIT) {
                unmapped_large=1;
                if(!can_l3_contig(&changes[i],va)) {
                    const size_t base_slot=(size_t)(((va>>12)&511u)&~15u);
                    for(size_t s=0;s<16;++s) {
                        if(leaf[base_slot+s]&CONTIG_BIT) {leaf[base_slot+s]&=~CONTIG_BIT;++r->descriptor_writes;}
                    }
                }
            }
        }""":
r"""        } else {
            const uint64_t prev=*entry;
            *entry=0;++r->descriptor_writes;++tlb_ops;
            if(prev&CONTIG_BIT) {
                if(!can_l3_contig(&changes[i],va)) {
                    unmapped_large=1;
                    const size_t base_slot=(size_t)(((va>>12)&511u)&~15u);
                    for(size_t s=0;s<16;++s) {
                        if(leaf[base_slot+s]&CONTIG_BIT) {leaf[base_slot+s]&=~CONTIG_BIT;++r->descriptor_writes;}
                    }
                }
            }
        }""",
r"""        /* Unmapping/splitting an L2 2 MiB block, a 64 KiB contiguous run, or >512 pages uses TLBIASID; smaller 4 KiB L3 unmaps use per-page TLBIVAL. */
        status=(!unmapped_large && changed<=ArmSmmu4KTlbPageLimit)?
            ArmSmmu4KSyncContextTlbPages(io,state->context_offset,context->asid,changes,change_count,budget,&r->synchronization):
            ArmSmmu4KSyncContextTlb(io,state->context_offset,context->asid,0,budget,&r->synchronization);""":
r"""        /* Unmapping whole 2 MiB L2 blocks (TLBIVA) and L3 / whole 64 KiB CONTIG_BIT runs (TLBIVAL)
         * within ArmSmmu4KTlbPageLimit ops preserves the rest of the process GPU TLB; L2 splits,
         * partial 64 KiB CONTIG breaks, or >512 TLB ops fall back to TLBIASID. */
        if(tb710fu_smmu_range_tlb && !unmapped_large && !unmap_l2_fell_through && tlb_ops>0 && tlb_ops<=ArmSmmu4KTlbPageLimit) {
            status=ArmSmmu4KSyncContextTlbRanges(io,state->context_offset,context->asid,changes,change_count,budget,&r->synchronization);
            __atomic_fetch_add(&tb710fu_smmu_large_stats[4],1u,__ATOMIC_RELAXED);
        } else {
            status=ArmSmmu4KSyncContextTlb(io,state->context_offset,context->asid,0,budget,&r->synchronization);
            __atomic_fetch_add(&tb710fu_smmu_large_stats[5],1u,__ATOMIC_RELAXED);
        }""",
}
