"""The Media app without the console: what the sent file installs (instalar.h) and how the app turns hirEngine on (app/motor.hpp), with
a made-up ELF loader on port 9021. Run by test.sh: "app"."""
import glob, os, socket, subprocess, threading, time

WORK, APP, ELF = '/tmp/t', '/tmp/d/homebrew/PPSA97244', '/tmp/hirEngine.elf'
open(ELF, 'wb').write(os.urandom(1_300_000))
got, running = [], []

def loader():   # reads to the end, as the real one, and starts what it was given; the app must have sent every byte
    s = socket.create_server(('127.0.0.1', 9021))
    while True:
        c, _ = s.accept(); data = b''
        while part := c.recv(1 << 16): data += part
        got.append(data)
        if data != b'': running.append(subprocess.Popen(['/tmp/cheats-pc-1']))

def ask(line):
    try: s = socket.create_connection(('127.0.0.1', 8098), 5)
    except OSError: return ''
    s.sendall(line.encode() + b'\n'); data = b''
    while part := s.recv(65536): data += part
    s.close(); return data.decode()

def until(ok, what, seconds=20):
    end = time.time() + seconds
    while time.time() < end:
        if ok(): return
        time.sleep(.03)
    raise AssertionError(f'{what}: {said}\n{log()}')

def log(): return open(WORK + '/log.txt').read() if os.path.exists(WORK + '/log.txt') else ''
def tree(of): return {os.path.relpath(p, of): open(p, 'rb').read() for p in glob.glob(of + '/**', recursive=True) if os.path.isfile(p)}

said = []
def app():
    p = subprocess.Popen(['/tmp/app-teste', ELF], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True); said.clear()
    threading.Thread(target=lambda: [said.append(l.strip()) for l in p.stdout], daemon=True).start()
    return p
def press(p): p.stdin.write('x'); p.stdin.flush()
def state(): return said[-1].split('|')[0] if said else ''

print('no loader: says so; then with one: every byte arrives, on')
os.makedirs('/tmp/d', exist_ok=True)
p = app(); until(lambda: state() == 'no_loader', 'no loader')
threading.Thread(target=loader, daemon=True).start(); time.sleep(.3)
press(p); until(lambda: state() == 'entering', 'on'); assert got == [open(ELF, 'rb').read()] and 'starting|' in said

print('the first one started installed the app, all of it, and nothing was left behind')
until(lambda: 'installed!' in log(), 'installed'); assert tree(APP) == tree('/tmp/app-1') and len(tree(APP)) == 4 and os.listdir('/tmp/d') == ['homebrew'], os.listdir('/tmp/d')

print('the menu goes in with the app open; a game open is said by its name')
home = subprocess.Popen(['/tmp/inicio-teste'], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL)
until(lambda: state() == 'on', 'menu in', 25)
game = subprocess.Popen(['/tmp/jogo-teste'], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL); until(lambda: said[-1] == 'on|A "test" game', 'the game')
game.kill(); game.wait(); until(lambda: said[-1] == 'on|', 'no game')

print('opened again with it on: nothing is sent; off and on by the button')
p.kill(); p = app(); until(lambda: state() == 'on', 'already on'); assert len(got) == 1 and 'starting|' not in said, said
press(p); until(lambda: state() == 'off', 'off'); assert running[0].wait(20) == 0 and ask('estado') == ''
time.sleep(2.5); assert state() == 'off' and len(got) == 1, 'stays off'
press(p); until(lambda: state() == 'on', 'on again', 25); assert len(got) == 2

print('a newer file sent: takes over, the app is updated, and the open app does not put the old one back')
two = subprocess.Popen(['/tmp/cheats-pc-2']); assert running[1].wait(20) == 0
until(lambda: 'hirEngine updated' in log(), 'updated'); time.sleep(3); assert len(got) == 2 and state() in ('on', 'entering'), said
assert tree(APP) == {**tree('/tmp/app-1'), **tree('/tmp/app-2')} and os.listdir('/tmp/d') == ['homebrew']
ask('sair'); assert two.wait(20) == 0
again = subprocess.Popen(['/tmp/cheats-pc-2']); until(lambda: ask('estado'), 'again'); time.sleep(1); assert 'hirEngine installed' not in log() and 'hirEngine updated' not in log(), 'the same one: left alone'
home.kill(); ask('sair'); assert again.wait(20) == 0; p.kill()
