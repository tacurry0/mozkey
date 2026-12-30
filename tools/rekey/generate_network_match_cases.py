"""Independent deterministic offline CIDR comparison fixture."""
from pathlib import Path
import random
import ipaddress
import sys

d=Path(sys.argv[1]);d.mkdir(parents=True,exist_ok=True)
rng=random.Random(536)
nets=[];ips=[]
for version in [4,6]:
    bits=32 if version==4 else 128
    address=ipaddress.IPv4Address if version==4 else ipaddress.IPv6Address
    for i in range(100):
        prefix=rng.randrange(0,bits+1)
        net=ipaddress.ip_network((address(rng.getrandbits(bits)),prefix),strict=False)
        nets.append(net)
    for i in range(650):
        if i<300:
            n=rng.choice([v for v in nets if v.version==version])
            a=int(n.network_address)+rng.randrange(n.num_addresses)
        else:
            a=rng.getrandbits(bits)
        ips.append(address(a))
(d/'networks.tsv').write_text('\n'.join(str(n) for n in nets))
(d/'ips.tsv').write_text('\n'.join(str(a) for a in ips))
with (d/'expected.tsv').open('w') as f:
    for ip in ips:
        found=[n for n in nets if n.version==ip.version and ip in n]
        longest=max((n.prefixlen for n in found),default=0)
        f.write(f'{ip}\t{len(found)}\t{longest}\t{sum(n.prefixlen==longest for n in found)}\n')
