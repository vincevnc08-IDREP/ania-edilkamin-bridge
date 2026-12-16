from pathlib import Path
import socket,struct,re,os,argparse
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305
root=Path(__file__).resolve().parent.parent
def package():
    img=(root/'build/nano33_gateway.ino.bin').read_bytes()
    rev=int(re.search(r'versionAnia=(\d+);',(root/'nano33_gateway/recovery.h').read_text())[1])
    sp,pc=struct.unpack_from('<II',img)
    if not (0x20000000<=sp<=0x20008000 and pc%2 and 8192<pc<8192+len(img) and 8192<=len(img)<=126720):raise ValueError('Image Nano 33 IoT invalide')
    img+=b'\xff'*(-len(img)%256)
    key=(root/'update.key').read_bytes()
    if key not in img or b'READY26' not in img:raise ValueError('Clé ou programme incompatible')
    cipher=ChaCha20Poly1305(key)
    h=struct.pack('<4sII12s',b'AN33',rev,len(img),os.urandom(12))
    h2=h[:-1]+bytes([h[-1]^1])
    packet=h+cipher.encrypt(h[12:],b'',h)+cipher.encrypt(h2[12:],img,h2)
    assert cipher.decrypt(h[12:],packet[24:40],h)==b''
    assert cipher.decrypt(h2[12:],packet[40:],h2)==img
    return packet,rev
if __name__=='__main__':
    a=argparse.ArgumentParser()
    a.add_argument('--host')
    args=a.parse_args()
    packet,rev=package()
    print('Image vérifiée',rev,len(packet))
    if args.host:
        token=re.search(r'#define ANIA_LINK_TOKEN\s+"([^"]+)"',(root/'nano33_gateway/secrets.h').read_text())[1]
        with socket.create_connection((args.host,18765),timeout=15) as s:
            r=s.makefile('rb')
            s.sendall(b'AUTH '+token.encode()+b'\n')
            if r.readline(80).strip()!=b'ANIA_DUAL 1':raise RuntimeError('Connexion refusée')
            s.sendall(b'OTA26\n')
            if r.readline(80).strip()!=b'READY26':raise RuntimeError('Module non prêt')
            s.sendall(packet)
            if r.readline(80).strip()!=b'VERIFIED':raise RuntimeError('Vérification non confirmée. Ne pas répéter automatiquement.')
            print('Transfert confirmé, contrôler la reprise dans HA')
