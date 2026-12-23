"""Paired sensitivity test: fixed DAG, no invented timing for individual EBOOT effects.
The workload parameters are synthetic defaults, or supplied privately from a log.
It tests whether the SAME wait edges still work when CPU/GPU service is shortened.
It does not infer actual savings from the patch bytes.
"""
import itertools, random, statistics, sys
rng=random.Random(160)
# n, CPU service, GPU service, desired frame; synthetic defaults only
rows=[(1280,11.,21.,25.),(900,9.,15.,21.)]
if len(sys.argv)>1:
    rows=[tuple(float(v) for v in x.split(',')) for x in sys.argv[1:]]
def replay(arrivals, services, cpu_factor, gpu_factor, phase, tail):
    finish=0.; idle=0.; waits=0.
    for a,g in zip(arrivals,services):
        release=phase+a*cpu_factor
        idle+=max(0,release-finish)
        waits+=max(0,finish-release)
        finish=max(finish,release)+g*gpu_factor
    return finish+tail,idle,waits
for n,cpu,gpu,frame in rows:
    base=[];cases=[]
    for _ in range(1000):
        # Same paired inputs. Natural pass boundaries, no extra fences.
        q=3+rng.randrange(2)
        cuts=sorted(rng.sample(range(128,int(n)-128),q-1))+[int(n)]
        spends=[cuts[0]]+[b-a for a,b in zip(cuts,cuts[1:])]
        arrivals=[cpu*(x/n)**rng.uniform(.85,1.15) for x in cuts]
        arrivals.sort()
        weights=[s*rng.uniform(.6,1.4) for s in spends]
        services=[gpu*w/sum(weights) for w in weights]
        phase=max(0,frame-gpu-arrivals[0])
        tail=rng.expovariate(1/4) if rng.random()<.02 else 0.
        b=replay(arrivals,services,1,1,phase,tail)
        base.append(b)
        for cf,gf in itertools.product((1,.99,.95,.90),repeat=2):
            a=replay(arrivals,services,cf,gf,phase,tail)
            assert a[0]<=b[0]+1e-9  # Completion monotone at fixed boundaries.
            cases.append((b,a,cf,gf))
    print('fixed-DAG sensitivity',int(n), 'paired cases',len(cases),
          'completion regressions',sum(a[0]>b[0]+1e-9 for b,a,*_ in cases),
          'greater queue residence',sum(a[2]>b[2]+1e-9 for b,a,*_ in cases),
          'greater GPU idle',sum(a[1]>b[1]+1e-9 for b,a,*_ in cases))
    # A shorter GPU interval can increase idle and a faster CPU can increase
    # queue residence. Neither proves a real wait regression nor its absence.
