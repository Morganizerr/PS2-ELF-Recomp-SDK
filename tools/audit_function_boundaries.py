#!/usr/bin/env python3
"""Add conservative address-pattern diagnostics to an existing recompilation report.

Only unsupported-record observations are available here. Density is therefore
explicitly a candidate density among reported unsupported records, NOT an
instruction/code density. No report entries or readiness fields are changed.
"""
import argparse, collections, json
from pathlib import Path

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('report',type=Path)
    ap.add_argument('-o','--output',type=Path)
    args=ap.parse_args(); data=json.loads(args.report.read_text())
    groups=collections.defaultdict(list)
    for r in data.get('unsupported',[]):
        fn=r.get('function') or '<unknown>'
        try: pc=int(r.get('pc','0'),16)
        except (TypeError,ValueError): continue
        try: raw=int(r.get('raw','0'),16)
        except (TypeError,ValueError): raw=0
        groups[fn].append((pc,raw,bool(r.get('reachable_from_function_entry')),r))
    out=[]
    for fn, rows in groups.items():
        rows.sort(); pcs=[x[0] for x in rows]; raws=collections.Counter(x[1] for x in rows)
        gaps=[b-a for a,b in zip(pcs,pcs[1:])]
        repeated=[{'raw':f'0x{k:08x}','count':v} for k,v in raws.most_common(12) if v>1]
        reserved=[x for x in rows if (x[1]>>26)==0 and (x[1]&63) in {5,14,21,28,29,30,31,53,55,57,61}]
        if len(rows)<8: continue
        # Heuristic flags are intentionally descriptive, never conclusions.
        flags=[]
        if len(reserved)>=8: flags.append('reserved_SPECIAL_cluster')
        if repeated and repeated[0]['count']>=8: flags.append('highly_repeated_raw_encodings')
        if gaps and max(gaps)>=0x100: flags.append('large_address_gaps_between_unsupported_records')
        out.append({
            'function':fn,'unsupported_record_count':len(rows),
            'address_start':f'0x{pcs[0]:08x}','address_end':f'0x{pcs[-1]:08x}',
            'address_span_bytes':pcs[-1]-pcs[0]+4,
            'reachable_unsupported_record_count':sum(x[2] for x in rows),
            'reserved_SPECIAL_candidate_count':len(reserved),
            'largest_gap_bytes_between_unsupported_records':max(gaps,default=0),
            'most_repeated_raw_encodings':repeated,
            'flags':flags,
            'interpretation':'manual_review_only_possible_data_or_function_boundary_issue',
        })
    out.sort(key=lambda x:(-x['reserved_SPECIAL_candidate_count'],-x['unsupported_record_count'],x['function']))
    data['function_boundary_triage']={
        'policy':'diagnostic_only_unsupported_entries_and_coverage_unchanged',
        'limitation':'computed only from unsupported report records; not a complete instruction-density or CFG proof',
        'candidate_function_count':len(out),'functions':out}
    dest=args.output or args.report.with_name(args.report.stem+'-boundary-triage.json')
    dest.write_text(json.dumps(data,indent=2)+'\n')
    print(f'Wrote {dest}; candidate functions={len(out)}; no unsupported entries suppressed')
if __name__=='__main__': main()
