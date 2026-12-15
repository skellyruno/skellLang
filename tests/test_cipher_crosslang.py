"""Synthetic-only cross-language envelope differential test (Node/OpenSSL).
No production keys, ciphertext fixtures, or plaintext files are retained.
"""
import base64,json,os,shutil,subprocess,unittest
from skelllang.cipher import encrypt_source,decrypt_source,CipherError,MAX_SOURCE
NODE=r'''
const c=require('node:crypto');const fs=require('node:fs');
const magic=Buffer.from('SKELLENC\0');const info=Buffer.from('SkellCipher/source/v1/aes-256-gcm');
function key(k,s){return Buffer.from(c.hkdfSync('sha256',k,s,info,32));}
function seal(k,raw){const salt=c.randomBytes(32),nonce=c.randomBytes(12);const header=Buffer.from(JSON.stringify({alg:'AES-256-GCM+HKDF-SHA256',ctype:'skell-source-utf8',kid:'interop-test',nonce:nonce.toString('hex'),salt:salt.toString('hex'),v:1}));const length=Buffer.alloc(2);length.writeUInt16BE(header.length);const aad=Buffer.concat([magic,length,header]);const a=c.createCipheriv('aes-256-gcm',key(k,salt),nonce);a.setAAD(aad);return Buffer.concat([aad,a.update(raw),a.final(),a.getAuthTag()]);}
function open(k,blob){if(blob.length<27||!blob.subarray(0,9).equals(magic))throw Error('format');const n=blob.readUInt16BE(9),end=11+n;if(n<1||n>512||blob.length<end+16||blob.length>end+32768+16)throw Error('size');const raw=blob.subarray(11,end),h=JSON.parse(raw);if(Object.keys(h).sort().join(',')!=='alg,ctype,kid,nonce,salt,v'||JSON.stringify(Object.fromEntries(Object.entries(h).sort(([a],[b])=>a<b?-1:a>b?1:0)))!==raw.toString()||h.v!==1||h.alg!=='AES-256-GCM+HKDF-SHA256'||h.ctype!=='skell-source-utf8'||h.kid!=='interop-test'||!/^[0-9a-f]{24}$/.test(h.nonce)||!/^[0-9a-f]{64}$/.test(h.salt))throw Error('header');const a=c.createDecipheriv('aes-256-gcm',key(k,Buffer.from(h.salt,'hex')),Buffer.from(h.nonce,'hex'));a.setAAD(blob.subarray(0,end));a.setAuthTag(blob.subarray(-16));return Buffer.concat([a.update(blob.subarray(end,-16)),a.final()]);}
const results=[];for(const r of JSON.parse(fs.readFileSync(0,'utf8'))){try{const k=Buffer.from(r.key,'base64'),data=Buffer.from(r.data,'base64');results.push({ok:true,data:(r.mode==='seal'?seal(k,data):open(k,data)).toString('base64')});}catch(e){results.push({ok:false});}}process.stdout.write(JSON.stringify(results));
'''
def b64(x):return base64.b64encode(x).decode('ascii')
def mutate(blob,at):
    at=at%len(blob);return blob[:at]+bytes([blob[at]^1])+blob[at+1:]
@unittest.skipUnless(shutil.which('node'),'Node reference unavailable')
class CrossLanguageCipherTests(unittest.TestCase):
    def test_authorized_interoperability_and_rejection(self):
        requests=[];expected=[]
        def request(mode,key,data,expected_result):
            requests.append(dict(mode=mode,key=b64(key),data=b64(data)));expected.append(expected_result)
        for length in [0,1,15,16,17,63,64,1024,4096,MAX_SOURCE]:
            key=os.urandom(32);wrong=os.urandom(32);raw=(b'# synthetic source\n'*(length//19+1))[:length]
            blob=encrypt_source(raw,'interop-test',key)
            request('open',key,blob,raw);request('seal',key,raw,('sealed',key,raw))
            for bad,key2 in [(blob,wrong),(mutate(blob,-1),key),(mutate(blob,0),key),(blob[:-1],key),(blob+b'\x00',key)]:
                request('open',key2,bad,None)
                with self.assertRaises(CipherError):decrypt_source(bad,lambda _:key2)
        p=subprocess.run(['node','-e',NODE],input=json.dumps(requests),capture_output=True,text=True,check=True,timeout=30)
        actual=json.loads(p.stdout);self.assertEqual(len(actual),len(expected))
        for a,e in zip(actual,expected):
            if e is None:self.assertFalse(a['ok'])
            elif isinstance(e,tuple):
                self.assertTrue(a['ok']);blob=base64.b64decode(a['data'],validate=True);_,key,raw=e
                self.assertEqual(decrypt_source(blob,lambda kid:key if kid=='interop-test' else b''),raw)
            else:self.assertTrue(a['ok']);self.assertEqual(base64.b64decode(a['data'],validate=True),e)
if __name__=='__main__':unittest.main()
