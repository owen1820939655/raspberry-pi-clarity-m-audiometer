import os,pty,subprocess,struct,select,tempfile,zlib,time,math
with tempfile.TemporaryDirectory() as tmp:
    path=tmp+'/serial'
    def attach():
        m,s=pty.openpty()
        os.symlink(os.ttyname(s),path)
        return m,s
    def detach(m,s):
        os.unlink(path)
        os.close(m);os.close(s)
    p=subprocess.Popen(['build/test',path],stdin=subprocess.PIPE,text=True)
    def command(c):
        p.stdin.write(c+'\n');p.stdin.flush()
    def read(m,n):
        data=bytearray()
        while len(data)<443*n:
            assert select.select([m],[],[],5)[0],len(data)
            data.extend(os.read(m,443*n-len(data)))
        for i in range(n):
            b=data[i*443:i*443+443]
            assert struct.unpack_from('<4sBHI',b)==(b'AMTR',2,428,i)
            assert zlib.crc32(b[:-4])==int.from_bytes(b[-4:],'little')
        loud=struct.unpack_from('<5f',b,419)
        print(n,'verified',loud,flush=True)
        if n>100: assert -8<loud[0]<-4 and -6.5<loud[4]<-5
    def idle(m):
        time.sleep(.6)
        while select.select([m],[],[],0)[0]:os.read(m,4096)
        assert not select.select([m],[],[],.4)[0]
    try:
        time.sleep(.75)
        m,s=attach(); read(m,300)
        detach(m,s);time.sleep(1.6)
        m,s=attach();read(m,40)
        os.write(m,b'R');read(m,40)
        command('pause');idle(m);command('resume');read(m,40)
        command('sleep');idle(m);command('wake');read(m,40)
        print('PASS: 460 checked frames, reconnect, reset, pause, wake')
    finally:
        command('quit');assert p.wait(timeout=4)==0
