"""Everything together: the service (cheats.c), a home screen under Mono with the module in it (inicio.c, modulo.c), a made-up
controller and a real process as the game (jogo.c). Run by test.sh, in two halves at once: "controle" and "motor"."""
import glob, os, signal, socket, subprocess, sys, time
from PIL import Image, ImageDraw, ImageFont

PART = sys.argv[1]
WORK = '/tmp/t'
KEYS = dict(l3=2, r3=4, options=8, cima=0x10, direita=0x20, baixo=0x40, esquerda=0x80, l1=0x400, triangulo=0x1000, circulo=0x2000, x=0x4000, quadrado=0x8000)

class Process:
    def __init__(self, path):
        self.p = subprocess.Popen([path], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    def tell(self, line): self.p.stdin.write(line + '\n'); self.p.stdin.flush()
    def end(self): self.p.kill(); self.p.wait()

class Game(Process):
    def __init__(self): super().__init__('/tmp/jogo-teste'); self.read()
    def read(self):
        coins, life, score, ammo, keys = self.p.stdout.readline().split()
        self.coins, self.life, self.score, self.ammo, self.keys = int(coins), float(life), float(score), int(ammo), int(keys)
    def do(self, what, by=0): self.tell(f'{what} {by}'); self.read()

def ask(line):
    s = socket.create_connection(('127.0.0.1', 8098), 20)
    s.sendall(line.encode() + b'\n')
    data = b''
    while part := s.recv(65536): data += part
    s.close()
    return data.decode()

def parsed(text):
    s = dict(erro=None, aviso='', achados=[], cheats=[], pid=0)
    for line in text.splitlines():
        k, *f = line.split('\t')
        if k == 'J': s.update(pid=int(f[0]), le=f[1] == '1', nome=f[2])
        if k == 'B': s.update(buscando=f[0] == '1', etapas=int(f[2]), n=int(f[3]), volta=f[4] == '1')
        if k == 'A': s['aviso'] = f[0]
        if k == 'E': s['erro'] = f[0]
        if k == 'R': s['achados'].append(dict(tipo=int(f[0]), end=f[1], valor=f[2], antes=f[3], fixo=f[4] == '1'))
        if k == 'C': s['cheats'].append(dict(tipo=int(f[0]), fixo=f[1] == '1', vivo=f[2] == '1', ligado=f[3] == '1', valor=f[4], agora=f[5], end=f[6], nome=f[7]))
    return s

def state(): return parsed(ask('estado'))
def error(line): return parsed(ask(line))['erro']

def until(ok, what, get=state, seconds=12):
    end = time.time() + seconds
    while time.time() < end:
        s = get()
        if ok(s): return s
        time.sleep(.03)
    raise AssertionError(f'{what}: {str(s)[:1500]}\n{log()[-1500:]}')

def search(line):
    assert error(line) is None, line
    s = until(lambda s: not s['buscando'], 'search end')
    print(f"  {line}: {s['n']} {s['aviso']}")
    return s

def keep(end, kind, value, name):   # a found one put in the list, with a value and a name, and turned on
    if error(f'adicionar {end} {kind}'): return False
    i = len(state()['cheats']) - 1
    return error(f'valor {i} {value}') is None and error(f'ligar {i}') is None and error(f'nome {i} {name}') is None

def log(): return open(WORK + '/log.txt').read()

def service(which):
    p = subprocess.Popen([f'/tmp/cheats-pc-{which}'])
    for _ in range(100):
        try: state(); return p
        except OSError: time.sleep(.05)
    raise AssertionError('the service did not start')

# ---- the menu, through the controller and what is on the screen ----

class Home(Process):
    def __init__(self): super().__init__('/tmp/inicio-teste')
    def __repr__(self): return ' | '.join(self.texts)
    def see(self):
        self.tell('ver')
        self.order = []
        signal.alarm(8)   # (a home screen that stopped is the worst this program could do)
        self.lines = lines = []
        while (line := self.p.stdout.readline().rstrip('\n')) != '.':
            lines.append(line)
            assert line or self.p.poll() is None, 'the home screen crashed: ' + '\n'.join(lines) + log()[-1500:]
            k, *f = line.split('\t')
            if k == 'K': self.kept, self.opens = f[0] == '1', int(f[1])
            if k == 'N': self.writes, self.frames = int(f[0]), int(f[1])
            if k == 'P':
                assert f[8] == 'False'   # not the theme's colour
                self.order.append(('P', [int(v) / 1000 for v in f[:8]]))
            if k == 'L':
                assert f[8] == 'False'
                self.order.append(('L', [int(v) / 1000 for v in f[:8]], int(f[9]), int(f[10]), f[11]))
            if k == 'I':
                assert f[8] == '2' and os.path.exists(f[9]), f
                self.order.append(('I', [int(v) / 1000 for v in f[:8]], f[9]))
        signal.alarm(0)
        self.icons = [os.path.basename(o[2])[:-4].split('-', 1)[1] for o in self.order if o[0] == 'I' and o[1][0] >= 0]
        self.texts = [o[4] for o in self.order if o[0] == 'L' and o[4]]
        return self
    def has(self, text): return any(text in t for t in self.texts)
    def press(self, *names, hold=.05):
        self.tell('botoes %x' % sum(KEYS[n] for n in names)); time.sleep(hold)
        self.tell('botoes 0'); time.sleep(.05)
    def wait(self, text, seconds=20): return until(lambda h: h.has(text), 'on screen: ' + text, self.see, seconds)
    def here(self):   # what is written on the blue bar
        self.see()
        x, y, w, h = [o[1] for o in self.order if o[0] == 'P' and o[1][0] >= 0 and o[1][3] == 50 and tuple(round(v * 255) for v in o[1][4:7]) == (0, 0x99, 0xff)][-1][:4]
        return ' '.join(o[4] for o in self.order if o[0] == 'L' and o[4] and y <= o[1][1] + o[1][3] / 2 <= y + h and x <= o[1][0] + 1 < x + w)
    def go(self, text):
        for _ in range(12):
            if self.here().lstrip('» ').startswith(text): return   # (what opens has its sign written first)
            self.press('baixo')
        raise AssertionError(f'no row {text}: {self.here()} in {self.texts}')
    def choose(self, text): self.go(text); self.press('x')
    def title(self, text): return until(lambda h: text in h.texts, 'the screen ' + text, self.see, 20)
    def number(self, text):
        self.wait('OK')
        order = '123456789-0,'
        column, row = 1, 1
        for c in text:
            i = order.index(c)
            while row != i // 3: self.press('baixo' if i // 3 > row else 'cima'); row += 1 if i // 3 > row else -1
            while column != i % 3: self.press('direita' if i % 3 > column else 'esquerda'); column += 1 if i % 3 > column else -1
            self.press('x')
        self.press('options')
    def picture(self, name):
        self.see()
        paper = Image.new('RGBA', (1920, 1080), (52, 84, 74, 255))
        d = ImageDraw.Draw(paper)
        for i in range(0, 1920, 120): d.rectangle((i, 1080 - i % 700, i + 100, 1080), fill=(90, 130 + i % 60, 100, 255))   # some game
        for o in self.order:
            x, y, w, h, *rgba = o[1]
            colour = tuple(round(v * 255) for v in rgba)
            if o[0] == 'I':
                if x >= 0:
                    im = Image.open(o[2]).convert('RGBA').resize((round(w), round(h)), Image.BICUBIC)
                    im = Image.merge('RGBA', [c.point(lambda v, by=by: int(v * by)) for c, by in zip(im.split(), o[1][4:8])])
                    paper.paste(im, (round(x), round(y)), im)
            elif o[0] == 'P':
                layer = Image.new('RGBA', paper.size); ImageDraw.Draw(layer).rectangle((x, y, x + w - 1, y + h - 1), fill=colour)
                paper = Image.alpha_composite(paper, layer)
            elif o[4]:
                font = ImageFont.truetype(FONT, o[2] * 1.05) if FONT else ImageFont.load_default(o[2])
                wide, text = font.getlength(o[4]), o[4]
                if wide > w: print(f'    (does not fit: "{text}", {wide:.0f} in {w:.0f})')
                ImageDraw.Draw(paper).text((x + (w - wide) * o[3] / 2, y + h / 2), text, colour, font, 'lm')
        paper.convert('RGB').save(f'/out/tela-{name}.png')

def frozen(*_): raise AssertionError('the home screen froze\n' + log()[-1500:])
signal.signal(signal.SIGALRM, frozen)
FONT = next(iter(glob.glob('/fonts/segoeui.ttf')), None)
subprocess.run(['rm', '-rf', WORK]); os.makedirs(WORK)

print('the way in: with no game open, and then the controller')
one = service(1)
assert not state()['pid'] and 'Open a game' in error('buscar 2 1')
home = Home()
until(lambda t: 'hold L3 + R3' in t, 'module ready', log)
assert 'reported' not in log() and 'module E' not in log(), log()
home.press('l3', 'r3', hold=1); assert not home.see().texts, 'opened with no game in front'
g = Game()
s = until(lambda s: s['pid'], 'game seen')
assert s['nome'] == 'A "test" game' and s['le'], s
home.tell('camada 7')
home.press('l3', 'r3', hold=.3); assert not home.see().texts, 'a short press opened it'
home.press('l1', 'l3', 'r3', hold=1); assert not home.see().texts, "another program's combination opened it"
assert not home.kept
home.tell('botoes 6'); home.title('MAIN MENU'); assert home.kept, 'the game still gets the buttons'
home.tell('botoes 0'); home.wait('A "test" game'); home.picture('1-inicio')

if PART == 'controle':
    print('coins by the menu: first search, next search, a result, its value, its name, on')
    assert 'banner' in home.icons and 'logo' in home.icons and 'Search value' in home.here()
    home.press('x'); home.title('SEARCH VALUE'); assert 'enter' in home.here(); home.press('x'); home.title('OK'); home.picture('2-teclado'); home.number('500'); assert 'Search' in home.here() and '500' in home.texts
    home.press('x'); home.wait('Make the number change'); many = state()['n']; assert many > 1000 and '500' in home.here()
    g.do('ruido'); g.do('moedas', -50); home.picture('3-busca')
    home.choose('Results'); home.title('RESULTS'); home.title('1 / 100'); home.press('direita'); home.title('11 / 100'); home.press('cima'); home.press('cima'); home.press('esquerda'); home.title('1 / 100'); home.press('cima'); home.title('100 / 100'); home.press('baixo'); time.sleep(.6)
    home.picture('4-resultados'); home.press('circulo'); home.title('SEARCH VALUE')
    for _ in range(9):
        home.choose('Value'); home.number(str(g.coins)); value = g.coins
        before = state()['etapas']; assert 'Next search' in home.here(); home.press('x')
        s = until(lambda s: s['etapas'] > before and not s['buscando'], 'next search')
        if s['n'] <= 5: break
        home.title('SEARCH VALUE'); until(lambda h: 'Value' in h.here(), 'the cursor on the value', lambda: home); g.do('ruido'); g.do('moedas', -7)
    assert s['n'] == 1 and s['achados'][0]['valor'] == str(g.coins) and s['achados'][0]['fixo'], s
    home.title('RESULTS'); home.title('1 / 1'); assert str(g.coins) in home.here(), 'the cursor goes to the one found'
    was = g.coins; g.do('moedas', -3); home.wait(f'{g.coins}  (was {was})'); home.picture('5-achado')
    home.press('x'); home.title('NO NAME'); assert not state()['cheats'][0]['ligado'] and 'certo' not in home.icons
    home.press('circulo'); home.title('RESULTS'); home.press('x'); home.wait('already on the list'); home.press('circulo'); home.press('circulo'); home.title('MAIN MENU')
    home.choose('My cheats'); home.title('MY CHEATS'); home.press('triangulo'); home.title('NO NAME'); home.choose('Rename'); home.title('CHOOSE A NAME'); home.picture('6-nomes')
    home.choose('Money'); home.title('MONEY')
    home.choose('Change value'); home.title('CHANGE VALUE'); home.number('5000'); until(lambda s: s['cheats'][0]['valor'] == '5000', 'value'); time.sleep(.2); g.do('nada'); assert g.coins == 5000
    g.do('moedas', -1000); time.sleep(.2); g.do('nada'); assert g.coins == 4000, 'changed once, not kept'
    home.wait('4000  (active: 5000)'); home.choose('Active'); until(lambda s: s['cheats'][0]['ligado'], 'on'); time.sleep(.2); g.do('nada'); assert g.coins == 5000
    time.sleep(.6); home.picture('7-cheat'); assert 'certo' in home.icons
    home.press('circulo'); home.title('MY CHEATS'); assert 'Money' in home.here() and 'dinheiro' in home.icons; home.picture('8-cheats')
    g.do('moedas', -1000); time.sleep(.2); g.do('nada'); assert g.coins == 5000
    home.press('x'); until(lambda s: not s['cheats'][0]['ligado'], 'off'); g.do('moedas', -1000); time.sleep(.2); g.do('nada'); assert g.coins == 4000
    home.press('quadrado'); home.title('CHANGE VALUE'); home.press('circulo'); home.title('MY CHEATS'); home.press('circulo')

    print('the kinds of search, undo, new search')
    home.press('cima'); home.press('cima'); home.choose('Search value'); home.title('SEARCH VALUE'); home.go('Search type'); home.press('direita'); assert 'Increased' in home.here() and home.has('not needed')
    home.press('esquerda'); home.press('esquerda'); assert 'Unchanged' in home.here(); home.press('x'); home.press('x'); assert 'Increased' in home.here(); before = state()['etapas']
    home.press('options'); s = until(lambda s: s['etapas'] > before and not s['buscando'], 'more'); assert s['n'] == 1 and s['achados'][0]['antes'] == '4000'
    home.title('RESULTS'); home.press('circulo'); home.choose('Undo'); until(lambda s: s['etapas'] == before, 'undone')
    home.title('SEARCH VALUE'); home.choose('New search'); until(lambda s: not s['etapas'], 'new search'); home.wait('Automatic')
    home.go('Value type'); home.press('esquerda'); home.press('esquerda'); assert 'Float' in home.here()
    home.press('options'); s = until(lambda s: s['etapas'] == 1 and not s['buscando'], 'search by OPTIONS'); assert all(r['tipo'] == 4 for r in s['achados'])
    home.press('circulo'); home.see()
    if 'MAIN MENU' not in home.texts: home.press('circulo')
    home.title('MAIN MENU'); home.choose('My cheats'); home.press('triangulo'); home.title('MONEY'); home.press('cima'); assert 'Delete' in home.here(); home.press('x'); until(lambda s: not s['cheats'], 'deleted'); home.title('MY CHEATS')
    home.wait('No cheats yet'); home.press('circulo')

    print('closed: by the button, by the combination, by leaving the game; and the controller goes back')
    home.press('circulo'); home.see(); assert not home.texts and not home.order and not home.kept, home.order
    home.press('l3', 'r3', hold=1); home.title('MAIN MENU'); home.press('l3', 'r3', hold=1); assert not home.see().order and not home.kept
    home.tell('botoes 6'); home.title('MAIN MENU'); home.tell('botoes 2010'); time.sleep(.1); assert not home.see().order and home.kept, 'given back with the button still down'
    home.tell('botoes 0'); time.sleep(.1); assert not home.see().kept
    home.press('l3', 'r3', hold=1); home.title('MAIN MENU'); home.tell('camada 3'); time.sleep(.3); assert not home.see().order and not home.kept
    home.tell('camada 7'); home.press('l3', 'r3', hold=1); home.title('MAIN MENU')
    home.tell('camada %x' % 107); time.sleep(.3); assert not home.see().order and not home.kept, 'still open under the Control Center'
    home.tell('camada 7'); home.press('l3', 'r3', hold=1); home.title('MAIN MENU')
    time.sleep(1); a = home.see().writes; time.sleep(.5); assert home.see().writes == a, 'draws what is already there'
    assert home.kept; home.tell('parado 1'); time.sleep(2.6); home.tell('ver'); home.tell('parado 0'); home.see(); assert not home.kept, 'a stopped home screen keeps the controller'
    while home.p.stdout.readline() != '.\n': pass
    home.press('circulo')

else:
    print('coins by the socket: undo, limits')
    s = search('buscar -1 500'); many = s['n']; assert s['etapas'] == 1 and not s['volta']
    g.do('ruido'); g.do('moedas', 5); s = search('filtrar 0 505'); assert 0 < s['n'] < many and s['volta']
    assert error('voltar') is None and state()['n'] == many and 'undo' in error('voltar')
    while s['n'] > 1: g.do('ruido'); g.do('moedas', 5); s = search(f'filtrar 0 {g.coins}')
    coins = s['achados'][0]['end']
    assert error(f'adicionar {coins} 2') is None and 'already on' in error(f'adicionar {coins} 2') and state()['cheats'][0]['valor'] == '-'
    assert 'doesn\'t fit' in error('valor 0 99999999999') and 'doesn\'t fit' in error('valor 0 1,5')
    assert error('ligar 0') is None; was = g.coins; g.do('moedas', -9); time.sleep(.2); g.do('nada'); assert g.coins == was, 'kept at what it was'
    assert error('valor 0 5000') is None and error('nome 0 Money') is None; time.sleep(.2); g.do('nada'); assert g.coins == 5000
    c = state()['cheats'][0]; assert c['nome'] == 'Money' and c['fixo'] and c['vivo'] and c['ligado'], c
    assert error('desligar 0') is None

    print('life: a fraction seen as a whole number, with a comma, less and more')
    ask('limpar'); s = search('buscar 4 87'); assert s['n'] >= 1
    g.do('vida', -12.3); search('filtrar 2'); g.do('vida', -10); s = search('filtrar 0 65,1')
    hit = [r for r in s['achados'] if r['tipo'] == 4 and r['valor'] == '65.1']; assert len(hit) == 1, s
    g.do('vida', 5); assert search('filtrar 1')['n'] == 1
    assert search('filtrar 4')['n'] == 1
    assert search('filtrar 3')['n'] == 0
    assert error('voltar') is None and keep(hit[0]['end'], 4, '100.5', 'Health')
    g.do('vida', -30); time.sleep(.2); g.do('nada'); assert g.life == 100.5
    assert error(f'adicionar {coins} 1') is None and error('nome 2 Health') is None and [c['nome'] for c in state()['cheats']] == ['Money', 'Health', 'Health 2'] and error('apagar 2') is None
    assert [c['fixo'] for c in state()['cheats']] == [True, False]

    print('the other types')
    for order, at, kind, by, new in (('pontos', 'score', 5, 10, '77.25'), ('municao', 'ammo', 1, -4, '999'), ('chaves', 'keys', 0, 1, '99')):
        ask('limpar'); search(f'buscar {kind} {getattr(g, at)}')
        for _ in range(12):
            g.do('ruido'); g.do(order, by); s = search(f'filtrar 0 {getattr(g, at)}')
            if s['n'] <= 3: break
        for r in s['achados']: assert keep(r['end'], kind, new, 'Other')
        g.do('nada'); assert getattr(g, at) == float(new), (order, getattr(g, at))
        while len(state()['cheats']) > 2: assert error('apagar 2') is None

    print('stopped, too many, nonsense')
    ask('limpar'); ask('buscar 0 0'); ask('parar')
    s = until(lambda s: not s['buscando'], 'stop'); assert s['n'] == 0 and s['aviso'], s
    s = search('buscar 0 0'); assert 'Too many' in s['aviso'] and s['n'] == 0 and not os.path.exists(WORK + '/busca-nova.bin')
    for bad in ('', 'abc', '1e5', 'nan', '1.2.3', '--1', '9' * 40): assert error('buscar 2 ' + bad), bad
    for bad in ('', 'x', 'adicionar', 'adicionar 10 2', 'adicionar ffffffffffffffff 3', 'adicionar 10 9', 'ligar 99', 'ligar -1', 'nome 0', 'nome 9 a', 'valor 0', 'valor 0 x', 'apagar', 'filtrar 7', 'buscar 9 1', 'z' * 1500): assert error(bad), bad

    print("the game restarts: the program's value is found again, the other says it was lost")
    ask('limpar'); ask('buscar 0 7'); g.end(); until(lambda s: not s.get('buscando'), 'a search without its game ends', seconds=3)
    until(lambda s: not s['pid'], 'game gone'); home.tell('camada 3')
    g = Game(); s = until(lambda s: s['pid'], 'game again'); home.tell('camada 7')
    assert [(c['fixo'], c['vivo'], c['ligado']) for c in s['cheats']] == [(True, True, False), (False, False, False)], s['cheats']
    assert s['cheats'][0]['agora'] == '500' and 'moved' in error('ligar 1')
    home.press('l3', 'r3', hold=1); home.title('MAIN MENU'); home.choose('My cheats'); home.wait('search again'); home.choose('Money'); until(lambda s: s['cheats'][0]['ligado'], 'on'); time.sleep(.2); g.do('nada'); assert g.coins == 5000
    home.choose('Health'); home.wait('moved'); home.picture('9-perdido')
    s = search('buscar 4 87'); g.do('vida', -5)
    s = search('filtrar 0 82'); assert s['n'] == 1 and error(f"adicionar {s['achados'][0]['end']} 4") is None and error('nome 2 Health') is None
    s = state(); assert [(c['nome'], c['vivo'], c['valor']) for c in s['cheats']] == [('Money', True, '5000'), ('Health', True, '100.5')], s['cheats']
    assert error('ligar 1') is None; time.sleep(.2); g.do('nada'); assert g.life == 100.5
    home.press('l3', 'r3', hold=1); os.rename(WORK + '/icones', WORK + '/sem'); home.press('l3', 'r3', hold=1); home.wait('100.5'); assert not home.icons and '×' in home.texts and 'x' in home.texts
    home.picture('10-sem-icones'); home.press('l3', 'r3', hold=1); assert not home.see().order; os.rename(WORK + '/sem', WORK + '/icones')

    print('another version sent over this one: it takes over, and its module goes after the old one lets go')
    kept = glob.glob(WORK + '/TEST00001*.txt')[0]; text = open(kept).read(); assert 'Money' in text and '100.5' in text
    open(kept, 'w').write(text.replace('Money', 'Dinheiro').replace('Health', 'Vida').replace('100.5', '100,5'))   # as the first versions, in Portuguese, saved them
    two = service(2); one.wait(20)
    until(lambda t: 'another version' in t, 'old module let go', log); time.sleep(.3); assert not home.see().order and not home.kept
    s = until(lambda s: s['pid'], 'game, second copy'); assert [c['nome'] for c in s['cheats']] == ['Money', 'Health'] and s['cheats'][1]['valor'] == '100.5', s['cheats']
    until(lambda t: 'close the game' in t, 'asks for the game to be closed', log)
    g.end(); until(lambda t: 'hold L3 + R3' in t, 'second module ready', log)
    g = Game(); until(lambda s: s['pid'], 'game, third time'); home.press('l3', 'r3', hold=1); home.title('MAIN MENU')
    assert sum(t == 'MAIN MENU' for t in home.texts) == 1 and home.opens == 1, (home.texts, home.opens)

print('the service ends: the menu says so')
ask('sair'); assert (one if PART == 'controle' else two).wait(20) == 0
if PART == 'controle': home.press('l3', 'r3', hold=1)
home.wait('not answering'); home.press('circulo'); assert not home.see().order and not home.kept
assert home.p.poll() is None
g.end(); home.end()
print('\n'.join(l for l in log().splitlines() if 'module' in l)[:3000])
for bad in ('exception', 'does not exist', 'not found', 'missing', 'FAILED', 'could not'): assert bad not in log(), log()
assert not os.path.exists(WORK + '/lendo.txt')
print(PART + ': all good')
