#!/usr/bin/env python3
"""Conservatively identify suspicious clusters of reserved SPECIAL encodings.

This tool never removes entries from unsupported counts or changes porting readiness.
It adds a triage section to a copy of the report so analysts can inspect possible
embedded data / bad function boundaries before deciding whether an encoding is code.
"""
import argparse
import collections
import json
from pathlib import Path

RESERVED_SPECIAL_FUNCTS = {0x05, 0x0E, 0x15, 0x1C, 0x1D, 0x1E, 0x1F,
                           0x35, 0x37, 0x39, 0x3D}

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('report', type=Path)
    ap.add_argument('-o', '--output', type=Path)
    args = ap.parse_args()
    data = json.loads(args.report.read_text())
    rows = data.get('unsupported', [])
    by_function = collections.defaultdict(list)
    for row in rows:
        if row.get('category') != 'SPECIAL':
            continue
        raw = int(row.get('raw', '0'), 16)
        funct = raw & 0x3F
        if funct in RESERVED_SPECIAL_FUNCTS:
            by_function[row.get('function') or '<unknown>'].append({
                'pc': row.get('pc'), 'raw': row.get('raw'), 'funct': funct,
                'reachable': bool(row.get('reachable_from_function_entry')),
                'existing_data_heuristic': bool(row.get('suspected_embedded_data')),
            })
    clusters = []
    for fn, entries in sorted(by_function.items(), key=lambda kv: (-len(kv[1]), kv[0])):
        reachable = sum(x['reachable'] for x in entries)
        if len(entries) >= 8:
            clusters.append({
                'function': fn,
                'reserved_special_candidate_count': len(entries),
                'reachable_candidate_count': reachable,
                'funct_histogram': dict(sorted(collections.Counter(x['funct'] for x in entries).items())),
                'entries': entries,
                'interpretation': 'review_required_possible_embedded_data_or_function_boundary_merge',
            })
    data['unsupported_cluster_triage'] = {
        'policy': 'diagnostic_only_no_entries_suppressed_no_coverage_numbers_changed',
        'reserved_special_functs_checked': sorted(RESERVED_SPECIAL_FUNCTS),
        'cluster_count': len(clusters),
        'clusters': clusters,
    }
    out = args.output or args.report.with_name(args.report.stem + '-triage.json')
    out.write_text(json.dumps(data, indent=2) + '\n')
    print(f'Wrote {out}; clusters={len(clusters)}; no unsupported entries suppressed')

if __name__ == '__main__':
    main()
