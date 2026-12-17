"""Generate only the two R1 playback profiles from the verified vendor file."""
from hashlib import sha256
from pathlib import Path
from struct import unpack_from
import sys
data=Path(sys.argv[1]).read_bytes()
if sha256(data).hexdigest()!='e117ccb04b52d2893ad73fb98d639a5bb0185e3ab8cc48f9d2538dc15539f77a':
    sys.exit("Unexpected R1 amplifier profile")
for index,name,number in [(1,'music',0),(2,'off',11)]:
    row=80+index*64
    assert data[row+4:row+12]==b'aw87390\0'
    profile,kind,size,start=unpack_from('<HIII',data,row+26)
    assert profile==number and kind==4
    block=data[start:start+size]
    assert len(block)==size and sum(block[4:])==unpack_from('<I',block)[0]
    assert block[24:32]==b'AW87390\0' and unpack_from('<II',block,32)==(1,1)
    assert unpack_from('<I',block,40)[0]==(0 if number else 0x58)
    count=unpack_from('<I',block,60)[0]
    assert size==64+count*2
    print('static const uint8_t '+name+'[][2]={')
    for r,v in zip(block[64::2],block[65::2]):
        print('    {0x%02x,0x%02x},'%(r,v))
    print('};')
