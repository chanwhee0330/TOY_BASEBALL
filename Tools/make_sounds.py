# -*- coding: utf-8 -*-
"""
토이 베이스볼 효과음 합성 스크립트 (파이썬 + numpy, 외부 음원 없음)

실행:  python Tools/make_sounds.py            모든 효과음 생성
       python Tools/make_sounds.py hit        이름을 주면 그것만 생성
출력:  Assets/Sounds/<이름>.wav   (44.1kHz, 16비트, 모노)

효과음마다 함수 하나를 두고 SOUNDS 에 (함수, 음량) 으로 등록한다.
같은 시드로 늘 같은 소리가 나온다. 이름은 Game/Sound.cpp 의 파일 목록과 맞춘다.
이름이 _loop 로 끝나는 소리는 끝과 처음이 이어지게 만들어 반복 재생한다.
"""
import os
import sys
import wave

import numpy as np

RATE = 44100
PEAK = 0.89          # 음량 1.0 일 때의 최대 진폭 (약 -1 dBFS)


# ----------------------------------------------------------------------------
# 기본 도구
# ----------------------------------------------------------------------------
def timeline(seconds):
    return np.arange(int(RATE * seconds)) / RATE


def decay(t, tau):
    return np.exp(-t / tau)


def highpass(x, amount=1.0):
    """한 칸 차분으로 낮은 소리를 깎는 간단한 고역 통과"""
    y = np.empty_like(x)
    y[0] = x[0]
    y[1:] = x[1:] - amount * x[:-1]
    return y


def lowpass(x, cutoff):
    """1차 저역 통과 (cutoff Hz). 순서대로 계산해 타격음의 앞부분이 번지지 않는다"""
    a = np.exp(-2 * np.pi * cutoff / RATE)
    y = np.empty_like(x)
    acc = 0.0
    for i, v in enumerate(x):
        acc = (1 - a) * v + a * acc
        y[i] = acc
    return y


def band(x, lo, hi, soft=0.25):
    """주파수 영역에서 lo~hi Hz 만 남긴다 (경계는 부드럽게). 긴 잡음을 빠르게 거를 때 쓴다"""
    n = len(x)
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(n, 1 / RATE) + 1e-9
    g = np.ones_like(f)
    if lo > 0:
        g *= 1 / (1 + (lo / f) ** (2 / soft))
    if hi > 0:
        g *= 1 / (1 + (f / hi) ** (2 / soft))
    return np.fft.irfft(X * g, n)


def sweep(f0, f1, t, curve=1.0):
    """f0 에서 f1 로 바뀌는 사인파 (위상을 이어 붙인다)"""
    u = (t / t[-1]) ** curve
    f = f0 + (f1 - f0) * u
    return np.sin(2 * np.pi * np.cumsum(f) / RATE)


def tone(freq, t, kind='sine', vibrato=0.0, rate=5.5):
    """기본 파형. kind: sine, square, saw, bell(배음이 섞인 종소리)"""
    f = freq * (1 + vibrato * np.sin(2 * np.pi * rate * t))
    ph = 2 * np.pi * np.cumsum(f) / RATE
    if kind == 'square':
        return sum(np.sin(k * ph) / k for k in (1, 3, 5, 7, 9))
    if kind == 'saw':
        return sum(np.sin(k * ph) / k for k in range(1, 12))
    if kind == 'bell':
        return (np.sin(ph) + 0.45 * np.sin(2.0 * ph) * decay(t, 0.25)
                + 0.25 * np.sin(3.01 * ph) * decay(t, 0.12) + 0.12 * np.sin(4.2 * ph) * decay(t, 0.06))
    return np.sin(ph)


def env(t, attack=0.005, hold=0.0, release=0.1):
    """빠르게 올라가 hold 동안 유지하고 release 동안 지수적으로 줄어드는 포락선"""
    a = np.minimum(1.0, t / max(attack, 1e-6))
    r = np.where(t > attack + hold, np.exp(-(t - attack - hold) / release), 1.0)
    return a * r


def note(freq, length, kind='bell', **kw):
    t = timeline(length)
    return tone(freq, t, kind, kw.pop('vibrato', 0.0)) * env(t, **kw)


def seq(parts, gap=0.0):
    """(소리, 시작 시각) 목록을 한 줄로 섞는다"""
    end = max(int(start * RATE) + len(x) for x, start in parts)
    out = np.zeros(end)
    for x, start in parts:
        i = int(start * RATE)
        out[i:i + len(x)] += x
    return out


def room(x, rng, length=0.22, level=0.16, cutoff=3500):
    """야구장 울림: 감쇠하는 잡음을 임펄스 응답으로 써서 짧은 잔향을 더한다"""
    t = timeline(length)
    ir = rng.standard_normal(len(t)) * decay(t, length / 5)
    ir[: int(0.012 * RATE)] = 0.0            # 첫 반사음까지 잠깐 비운다
    ir = lowpass(ir, cutoff)
    wet = np.convolve(x, ir)[: len(x) + len(t)]
    wet *= level * np.max(np.abs(x)) / (np.max(np.abs(wet)) + 1e-12)
    out = np.zeros(len(wet))
    out[: len(x)] += x
    return out + wet


def fade_out(x, seconds=0.01):
    n = min(len(x), int(seconds * RATE))
    x[-n:] *= np.linspace(1, 0, n)
    return x








# ----------------------------------------------------------------------------
# 메뉴
# ----------------------------------------------------------------------------
def ui_move(rng):
    """메뉴 이동 '딸깍'"""
    return note(1320, 0.07, 'square', attack=0.001, release=0.018)


def ui_confirm(rng):
    """결정 '띠링'"""
    return seq([(note(988, 0.12, 'bell', release=0.05), 0.0),
                (note(1480, 0.30, 'bell', release=0.10), 0.07)])


def ui_deny(rng):
    """거부 '삐빅'"""
    return seq([(note(220, 0.09, 'square', release=0.04), 0.0),
                (note(185, 0.14, 'square', release=0.05), 0.10)])


# ----------------------------------------------------------------------------
# 개막·분위기
# ----------------------------------------------------------------------------
def brass(freq, length, rng):
    t = timeline(length)
    x = tone(freq, t, 'saw', vibrato=0.006, rate=5.0) * env(t, attack=0.025, hold=length * 0.55, release=length * 0.25)
    return band(x, 0, 2400)


def opening(rng):
    """개막 팡파레 '빰빰빰 빠-밤!'"""
    G4, C5, E5, G5 = 392.0, 523.3, 659.3, 784.0
    parts = [(brass(G4, 0.13, rng), 0.00), (brass(G4, 0.13, rng), 0.15), (brass(G4, 0.13, rng), 0.30),
             (brass(C5, 0.36, rng), 0.45), (brass(E5, 0.16, rng), 0.84),
             (brass(G5, 0.9, rng) + 0.6 * brass(E5, 0.9, rng) + 0.5 * brass(C5, 0.9, rng), 1.02)]
    x = seq(parts)
    t = timeline(len(x) / RATE)
    drum = band(rng.standard_normal(len(t)), 120, 3000)
    hits = sum(decay(np.maximum(t - s, 0), 0.04) * (t >= s) for s in (0.0, 0.15, 0.30, 0.45, 1.02))
    return room(x + 0.35 * drum * hits, rng, length=0.5, level=0.2)


# ----------------------------------------------------------------------------
# 투구
# ----------------------------------------------------------------------------
def charge_loop(rng):
    """투구 기계 충전 모터 '위이잉' (반복, 게임에서 음 높이를 올린다)
    잡음 없이 정수 Hz 사인파만 써서 1초마다 위상이 정확히 맞아 끊김 없이 이어진다."""
    t = timeline(1.0)
    w = lambda f: np.sin(2 * np.pi * f * t)
    x = w(150) + 0.55 * w(300) + 0.3 * w(450) + 0.18 * w(600) + 0.22 * w(900) + 0.1 * w(1350)
    return x * (1 + 0.06 * w(4))           # 모터가 도는 느낌의 느린 출렁임 (초당 4번, 아주 약하게)


def launch(rng):
    """발사 '퐁!': 압축 공기가 터지는 소리"""
    t = timeline(0.35)
    boom = sweep(160, 55, t, 0.5) * decay(t, 0.06)
    puff = band(rng.standard_normal(len(t)), 300, 4000) * decay(t, 0.03)
    air = band(rng.standard_normal(len(t)), 2000, 7000) * env(t, 0.01, 0.0, 0.08)
    return room(boom + 0.8 * puff + 0.25 * air, rng, length=0.15, level=0.1)


def mitt(rng):
    """포수 미트 '팡!': 가죽에 공이 꽂히는 소리"""
    t = timeline(0.2)
    slap = lowpass(band(rng.standard_normal(len(t)), 700, 4500), 4000) * decay(t, 0.008)
    body = np.sin(2 * np.pi * 210 * t) * decay(t, 0.025)
    return room(np.minimum(1, t / 0.0004) * (1.5 * slap + 0.5 * body), rng, length=0.18, level=0.14)


# ----------------------------------------------------------------------------
# 타격
# ----------------------------------------------------------------------------
def swing(rng):
    """스윙 '휙'"""
    t = timeline(0.28)
    shape = np.sin(np.pi * np.clip(t / 0.24, 0, 1)) ** 3
    noise = rng.standard_normal(len(t))
    lo = band(noise, 300, 900)
    hi = band(noise, 900, 3200)
    mix = np.clip(np.sin(np.pi * t / 0.24), 0, 1)   # 가운데에서 높은 소리가 커진다
    return shape * (lo * (1 - mix) + 1.4 * hi * mix)


def bat(rng, modes, thump_hz, click_cut, length, thump_gain, reverb):
    t = timeline(length)
    click = lowpass(lowpass(highpass(rng.standard_normal(len(t)), 0.9), click_cut), click_cut) * decay(t, 0.004)
    wood = np.zeros(len(t))
    for f, amp, tau in modes:
        f = f * (1 + 0.004 * rng.standard_normal())
        wood += amp * np.sin(2 * np.pi * f * t + rng.uniform(0, 2 * np.pi)) * decay(t, tau)
    pitch = thump_hz * (170 / 110) * np.exp(-t / 0.05) + thump_hz
    thump = np.sin(2 * np.pi * np.cumsum(pitch) / RATE) * decay(t, 0.022)
    x = np.minimum(1.0, t / 0.0008) * (1.6 * click + 0.55 * wood + thump_gain * thump)
    return room(fade_out(x, 0.05), rng, **reverb)


def hit(rng):
    """정타 '탁!': 나무 배트가 공을 때리는 짧고 둔탁한 소리"""
    return bat(rng, [(380, 1.00, 0.030), (820, 0.70, 0.020), (1350, 0.40, 0.012), (2100, 0.18, 0.007)],
               110, 1800, 0.18, 0.70, dict(length=0.14, level=0.10, cutoff=2500))


def hit_perfect(rng):
    """완벽한 타격 '따악!': 더 단단하고 길게 울리며 경기장에 메아리친다"""
    return bat(rng, [(420, 1.00, 0.045), (900, 0.80, 0.032), (1500, 0.55, 0.020), (2300, 0.30, 0.012)],
               120, 2600, 0.26, 0.90, dict(length=0.45, level=0.22, cutoff=3000))


def hit_weak(rng):
    """빗맞음 '툭'"""
    return bat(rng, [(300, 1.00, 0.018), (690, 0.50, 0.010)],
               95, 1100, 0.12, 0.60, dict(length=0.08, level=0.06, cutoff=2000))


# ----------------------------------------------------------------------------
# 타구 물리
# ----------------------------------------------------------------------------
def bounce(rng):
    """공 바운드 '통'"""
    t = timeline(0.15)
    body = sweep(260, 150, t) * decay(t, 0.03)
    tap = band(rng.standard_normal(len(t)), 600, 3000) * decay(t, 0.004)
    return body + 0.5 * tap


def fence(rng):
    """펜스 '쿵' + 철망이 떨리는 소리"""
    t = timeline(0.6)
    boom = sweep(110, 60, t, 0.5) * decay(t, 0.09)
    rattle = band(rng.standard_normal(len(t)), 1500, 6000) * decay(t, 0.12)
    rattle *= 0.6 + 0.4 * np.sign(np.sin(2 * np.pi * 23 * t))
    knock = band(rng.standard_normal(len(t)), 200, 1500) * decay(t, 0.01)
    return room(boom + 0.25 * rattle + 0.8 * knock, rng, length=0.3, level=0.15)


def pocket(rng):
    """수비에 걸림 '쏙': 구멍에 빨려 들어가는 소리"""
    t = timeline(0.22)
    return sweep(950, 260, t, 0.6) * env(t, 0.004, 0.08, 0.04)


# ----------------------------------------------------------------------------
# 판정
# ----------------------------------------------------------------------------
def call_strike(rng):
    """스트라이크 '딩!'"""
    return seq([(note(1320, 0.55, 'bell', attack=0.002, release=0.18), 0.0),
                (0.5 * note(1980, 0.4, 'bell', attack=0.002, release=0.1), 0.0)])


def call_ball(rng):
    """볼 '동'"""
    return note(587, 0.45, 'bell', attack=0.003, release=0.14)


def strikeout(rng):
    """삼진 '딩딩딩-'"""
    return seq([(call_strike(rng), 0.0), (call_strike(rng), 0.16), (note(1760, 0.8, 'bell', release=0.3), 0.32)])


def out_call(rng):
    """아웃 '뿌-': 낮은 버저. 살짝 어긋난 두 톱니파가 맞부딪혀 거칠게 울린다"""
    t = timeline(0.5)
    x = tone(110, t, 'saw') + tone(116, t, 'saw') + 0.5 * tone(165, t, 'saw')
    return band(x, 0, 1400) * env(t, 0.01, 0.38, 0.04)


def walk(rng):
    """볼넷 + 놀란 투수 '띠요옹'"""
    t = timeline(0.7)
    f = 220 + 500 * (t / t[-1]) ** 0.7
    wobble = 1 + 0.08 * np.sin(2 * np.pi * 9 * t) * (t / t[-1])
    return np.sin(2 * np.pi * np.cumsum(f * wobble) / RATE) * env(t, 0.01, 0.45, 0.1)






def firework(rng):
    """홈런 불꽃 '펑' (치직거리는 타다닥 소리는 뺐다)"""
    t = timeline(1.2)
    boom = sweep(90, 40, t, 0.4) * decay(t, 0.12) + 0.6 * band(rng.standard_normal(len(t)), 80, 900) * decay(t, 0.06)
    return room(boom, rng, length=0.6, level=0.25)


def score(rng):
    """득점 '띵동'"""
    return seq([(note(1319, 0.5, 'bell', release=0.15), 0.0), (note(1047, 0.9, 'bell', release=0.3), 0.22)])


def whistle(rng):
    """공수 교대 호루라기 '삑-삑'"""
    def blast(length):
        t = timeline(length)
        trill = 1 + 0.035 * np.sign(np.sin(2 * np.pi * 32 * t))   # 호루라기 속 구슬이 떨리는 소리
        x = np.sin(2 * np.pi * np.cumsum(2850 * trill) / RATE)
        breath = band(rng.standard_normal(len(t)), 2000, 6000)
        return (x + 0.15 * breath / np.std(breath)) * env(t, 0.01, length - 0.06, 0.02)
    return room(seq([(blast(0.16), 0.0), (blast(0.42), 0.24)]), rng, length=0.35, level=0.2)


def gameset(rng):
    """게임 셋 사이렌 '뿌우-'"""
    t = timeline(1.5)
    x = sum(tone(f, t, 'saw') for f in (233.1, 293.7, 349.2))
    return room(band(x, 0, 1800) * env(t, 0.06, 1.0, 0.25), rng, length=0.6, level=0.2)


def win(rng):
    """승리 팡파레"""
    C5, E5, G5, C6 = 523.3, 659.3, 784.0, 1046.5
    parts = [(brass(C5, 0.14, rng), 0.0), (brass(E5, 0.14, rng), 0.15), (brass(G5, 0.14, rng), 0.30),
             (brass(C6, 1.2, rng) + 0.7 * brass(G5, 1.2, rng) + 0.6 * brass(E5, 1.2, rng), 0.45)]
    return room(seq(parts), rng, length=0.6, level=0.2)


def draw(rng):
    """무승부 징글: 끝이 열린 담담한 두 음"""
    return room(seq([(note(523.3, 0.5, 'bell', release=0.2), 0.0), (note(587.3, 0.5, 'bell', release=0.2), 0.25),
                     (note(523.3, 1.1, 'bell', release=0.4), 0.5)]), rng, length=0.5, level=0.2)


# 이름: (함수, 음량). 음량은 소리끼리의 크기 차이다 (1.0 이 가장 크다).
SOUNDS = {
    'ui_move': (ui_move, 0.35),
    'ui_confirm': (ui_confirm, 0.5),
    'ui_deny': (ui_deny, 0.45),
    'opening': (opening, 0.8),
    'charge_loop': (charge_loop, 0.4),
    'launch': (launch, 0.75),
    'mitt': (mitt, 0.8),
    'swing': (swing, 0.55),
    'hit': (hit, 0.9),
    'hit_perfect': (hit_perfect, 1.0),
    'hit_weak': (hit_weak, 0.75),
    'bounce': (bounce, 0.6),
    'fence': (fence, 0.85),
    'pocket': (pocket, 0.45),
    'call_strike': (call_strike, 0.55),
    'call_ball': (call_ball, 0.5),
    'strikeout': (strikeout, 0.6),
    'out': (out_call, 0.35),
    'walk': (walk, 0.35),
    'firework': (firework, 0.8),
    'score': (score, 0.6),
    'whistle': (whistle, 0.55),
    'gameset': (gameset, 0.7),
    'win': (win, 0.8),
    'draw': (draw, 0.6),
}


def write_wav(path, x, gain, loop):
    x = x.copy() if loop else fade_out(x.copy())
    x *= gain * PEAK / (np.max(np.abs(x)) + 1e-12)
    data = (np.clip(x, -1, 1) * 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(data.tobytes())
    print('%-16s %5.2fs %8d bytes' % (os.path.basename(path), len(x) / RATE, os.path.getsize(path)))


def main(names):
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out = os.path.join(root, 'Assets', 'Sounds')
    os.makedirs(out, exist_ok=True)
    for name in names or SOUNDS:
        func, gain = SOUNDS[name]
        rng = np.random.default_rng(sum(map(ord, name)))
        write_wav(os.path.join(out, name + '.wav'), func(rng), gain, name.endswith('_loop'))


if __name__ == '__main__':
    main(sys.argv[1:])
