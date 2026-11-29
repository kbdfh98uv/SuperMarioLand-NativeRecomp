"""Read incoming machine-level call counts from Callgrind call arcs."""
import collections
import re
TARGETS=('gb_tick','gb_read8','gb_write8')

def call_counts(path):
    names={}
    callee=None
    counts=collections.Counter()
    for line in path.read_text().splitlines():
        if line.startswith(('fn=','cfn=')):
            kind, value=line.split('=',1)
            match=re.fullmatch(r'\((\d+)\)(?: (.*))?',value)
            if match:
                key,name=match.groups()
                if name is not None:names[key]=name
                value=names[key]
            if kind=='cfn':callee=value
            else:callee=None
        elif line.startswith('calls='):
            if callee is None:raise ValueError('Call arc has no callee')
            count=int(line[6:].split()[0])
            for target in TARGETS:
                if callee==target or callee.startswith(target+'.'):
                    counts[target]+=count
    return {target:counts[target] for target in TARGETS}

def report_calls(path,game,mode,phase):
    counts=call_counts(path)
    if not counts['gb_tick']:raise ValueError('No physical gb_tick calls recorded')
    print(game,mode,phase,'machine call counts',counts,flush=True)
