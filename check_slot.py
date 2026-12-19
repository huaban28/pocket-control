"""Read-only check of the app image against the original board dump."""
from pathlib import Path
import sys,hashlib,struct
root=Path(__file__).resolve().parent.parent
sys.path.insert(0,str(root/'passport-board/tools'))
from verify_firmware import parse_partition_table
backup=Path(sys.argv[1])
original=backup.read_bytes()
assert len(original)==8388608
assert hashlib.sha256(original).hexdigest().lower()==(backup.parent/'SHA256.txt').read_text().split()[0].lower()
parts,checksum=parse_partition_table(original[0x8000:0x8c00])
assert checksum
slot=next(p for p in parts if p.label=='factory' and p.kind==p.subtype==0)
assert slot.offset==0x10000 and slot.size==0x400000
def info(data):
    assert data[0]==0xe9 and int.from_bytes(data[12:14],"little")==5
    assert data[32:36]==bytes.fromhex("3254cdab")
    return data[144:176].split(bytes(1))[0].decode("ascii")
print("Original IDF:",info(original[slot.offset:slot.end]))
print("Verified original partition checksum",[(p.label,hex(p.offset),hex(p.size)) for p in parts])
if len(sys.argv)>2:
    image=Path(sys.argv[2]).read_bytes()
    print("New IDF:",info(image))
    assert hashlib.sha256(image[:-32]).digest()==image[-32:]
    assert len(image)<=0x300000
    end=slot.offset+((len(image)+4095)//4096)*4096
    assert end<=slot.end and all(p==slot or p.end<=slot.offset or p.offset>=end for p in parts)
    print("App-only footprint",hex(slot.offset),hex(end),"exclusive")
    print("Image bytes",len(image),"SHA256",hashlib.sha256(image).hexdigest())
    print("Offline range check passed. Boot compatibility requires device testing.")
