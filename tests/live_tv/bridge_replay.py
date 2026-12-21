"""True MoonTV Windows sender -> local loopback HTTP -> actual target C wire parser.
Only generated HLS files. No real stations, no credentials and no external network.
"""
from pathlib import Path
import socket, subprocess, sys, tempfile, threading, time
ROOT=Path(__file__).resolve().parents[2]
CHECK=ROOT/'.sdk/check/live-tv'
SENDER=ROOT.parent/'MoonTV/sender'
assert SENDER.is_dir(),'Prepare the existing MoonTV Windows bridge, then rerun -BridgeReplay'
sys.path.insert(0,str(SENDER))
import live_source as live
import moontv as app
import mtv_wire as wire

HOSTS=frozenset({'station.example'})
URL='https://station.example/live.m3u8'
LOOP='127.0.0.1'
receiver=CHECK/'receiver.exe'
exe=wire.trusted_exe()
with tempfile.TemporaryDirectory(prefix='synthetic-',dir=CHECK) as tmp:
    temp=Path(tmp)
    subprocess.run([str(exe),'-hide_banner','-nostdin','-loglevel','error',
        '-f','lavfi','-i','testsrc2=size=384x216:rate=25',
        '-f','lavfi','-i','sine=frequency=550:sample_rate=48000',
        '-t','6','-threads','2','-c:v','libx264','-pix_fmt','yuv420p',
        '-g','50','-sc_threshold','0','-c:a','aac','-f','hls','-hls_time','2',
        '-hls_flags','omit_endlist','-hls_segment_filename','mock%02d.ts','live.m3u8'],
        cwd=temp,check=True,timeout=25,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
    files={p.name:p.read_bytes() for p in temp.iterdir()}
    assert set(files)=={'mock00.ts','mock01.ts','mock02.ts','live.m3u8'}

def fixture(channel,stop):
    def fake_https(url,hosts,_limit):
        assert hosts==HOSTS and url.startswith('https://station.example/')
        return url,files[url.rsplit('/',1)[-1]]
    return live.transport_stream(channel,stop,fake_https)

clients=[]
with app.TVServer((LOOP,0),[('ONE',URL,HOSTS),('TWO',URL,HOSTS)],exe) as server:
    assert server.server_address[0]==LOOP
    def factory(channel,ffmpeg):
        r=wire.Receiver(channel,ffmpeg,fixture)
        clients.append(r)
        return r
    server.receiver_factory=factory
    host=f'{LOOP}:{server.server_port}'
    thread=threading.Thread(target=server.serve_forever,kwargs={'poll_interval':0.05},daemon=True)
    thread.start()
    try:
        for ch,frames in ((3,0),(1,25),(2,4),(1,4)):
            subprocess.run([str(receiver),'--http-request',host,str(ch)],cwd=ROOT,check=True,timeout=10)
            request=(CHECK/'request.bin').read_bytes()
            with socket.create_connection(server.server_address,timeout=10) as s,s.makefile('rb') as stream:
                s.sendall(request)
                body=bytearray()
                for _ in range(16):
                    line=stream.readline(384)
                    assert line and len(body)+len(line)<=2048
                    body+=line
                    if line==b'\r\n':break
                else:raise AssertionError('no end to HTTP headers')
                if not frames:
                    assert body.startswith(b'HTTP/1.0 404'),body
                    assert len(clients)==0
                    continue
                assert body.startswith(b'HTTP/1.0 200')
                for i in range(frames):
                    for code,offset in ((b'V',0),(b'A',0),(b'A',50)):
                        head=wire.exact(stream,16)
                        magic,kind,pts,size=wire.HEADER.unpack(head)
                        assert (magic,kind,pts)==(b'MTV1',code,i*100+offset)
                        assert 0<size<=65536
                        body.extend(head+wire.exact(stream,size))
            target=CHECK/f'replay-{ch}-{frames}.bin'
            target.write_bytes(body)
            subprocess.run([str(receiver),'--replay',str(target),str(frames)],cwd=ROOT,check=True,timeout=10)
            until=time.monotonic()+5
            while not clients[-1].stop.is_set() or clients[-1].process.poll() is None:
                assert time.monotonic()<until,'sender did not tear the session down'
                time.sleep(0.02)
    finally:
        server.shutdown()
        thread.join(5)
        assert not thread.is_alive()
assert [c.channel[0] for c in clients]==['ONE','TWO','ONE']
assert all(x.stop.is_set() and x.process.poll() is not None for x in clients)
print('PASS actual MoonTV localhost replay: 404, channel 1 -> 2 -> 1, 33 JPEG/66 PCM, each decoder closed; no real source')
