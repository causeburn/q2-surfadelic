"""Starts the Q2 binary under qemu with the pretend panel, feeds it input as the firmware would, and keeps pictures and sound.
   play.py SYSROOT CARD_FOLDER SHIM OUT"""
import os, socket, subprocess, sys, time
root, card, shim, out = sys.argv[1:5]
fb = out + '/fb.raw'
open(fb, 'wb').write(bytes(320 * 750 * 4))
open(out + '/asound.conf', 'w').write(f'pcm.fake {{ type file slave.pcm "null" file "{out}/sound.raw" format "raw" }}\npcm.null {{ type null }}\n')
env = dict(os.environ, SHIM_FB=fb, Q2_APP_DIR=card)
p = subprocess.Popen(['qemu-mipsel-static', '-cpu', 'P5600', '-L', root, '-E', 'LD_PRELOAD=' + shim, '-E', 'LD_LIBRARY_PATH=/lib:/usr/lib',
                      '-E', f'ALSA_CONFIG_PATH={out}/asound.conf', card + '/q2-surfadelic', 'fake', '100'], env=env)
s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
sock = '/tmp/q2-surfadelic.input.sock'
def send(*m):
    for x in m:
        s.sendto(x.encode(), sock)
def key(c): send(f'k d {c}'); time.sleep(.06); send(f'k u {c}'); time.sleep(.3)
def shot(name):
    from PIL import Image
    y = int(open(fb + '.page').read() or 0)
    d = open(fb, 'rb').read()[y * 1280:(y + 375) * 1280]
    Image.frombytes('RGB', (320, 375), d, 'raw', 'BGRX').transpose(Image.Transpose.ROTATE_90).save(f'{out}/{name}.png')
for _ in range(100):
    if os.path.exists(sock): break
    time.sleep(.05)
time.sleep(.5)
C, R, P, L, N = 218, 170, 171, 222, 223
try:
    shot('q0')
    for _ in range(3): key(C)
    shot('q1')
    key(C); send('v 40'); shot('q2'); key(C); time.sleep(3)
    shot('q3')
    for i in range(120): send(f'w {[4, -4][i // 12 % 2]}'); time.sleep(1 / 60)
    shot('q4'); key(R); send('v 44'); time.sleep(.2); shot('q5')
    print('volume asked:', open('/tmp/q2-surfadelic.volume').read().split()); key(N); time.sleep(.2)
    print('volume asked:', open('/tmp/q2-surfadelic.volume').read().split())
    send('w -14', 'w -14'); key(C); time.sleep(1); shot('q6')
    t = time.time(); p.terminate(); print('exit', p.wait(5), 'after %.2f s' % (time.time() - t))
finally:
    if p.poll() is None: p.kill()
print('socket left behind:', os.path.exists(sock)); print(open(card + '/userdata/save.txt').read()[:80])
