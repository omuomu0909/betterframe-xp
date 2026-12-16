#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""betterframe-xp-sharpen: Frame 標準シャープ（ディスプレイのハードウェア）の強さを、100% より上げて保つ。

BetterFrame XP の一部。パネルとは別のプロセスで、params.conf の次のキーだけで動く（0.25 秒ごとに読み直す）。
  hwSharpenPercent   100〜200。100 = Frame の最大（何もしない）。上は 200 まで。無いときは 100

仕組み
  - Frame 標準シャープは、SteamVR のドライバー（driver_cv）が「設定 steamvr.hwSharpening（0〜1）× 100」を
    DPU（ディスプレイコントローラー）の debugfs に書いて決まる:
      /sys/kernel/debug/dri/<dpu>/debug/cac_sharpness_r と cac_sharpness_g（どちらも u8、同じ値を書く）
    ドライバーは 100 を超えない。このヘルパーが、同じ 2 つのファイルへ 101〜200 を直接書く。
  - 書くのは「その 2 つのファイルだけ」。値は 100〜200 の整数に丸める（201 以上は書かない。256 以上は u8 が折り返すので絶対に書かない）。
  - 書いたあと必ず読み戻す。違ったら書き直し、状態に出す。
  - ドライバーは SteamVR の起動時と、SteamVR のスライダーを動かしたときに書き直す。戻されたら、読み戻しで見つけて書き直す
    （60 秒に 5 回を超えたら、30 秒だけ手を引く = 取り合いにならない）。
  - 安全: 次のときは、すぐ 100 に戻す。
      * このヘルパーが止まる（SIGTERM / SIGINT / 終了）。落ちても、次の起動で戻す（state.json）。systemd の ExecStopPost でも戻す
      * パネルが動いていない（パネルが 10 秒より長く heartbeat を書かない）
      * dmesg に、起動後の新しい「dpu error」が出た（ディスプレイの異常。値を変えるまで、100 のまま止まる）
      * hwSharpenPercent が 100 になった
  - 状態は $XDG_RUNTIME_DIR/betterframe-xp/hw-sharpen に 1 秒ごとに書く（パネルが表示に使う）。

止め方: params.conf の hwSharpenPercent を 100 にする（パネルの「シャープ」タブの「100% に戻す」、または
  betterframectl sharpen reset）。プロセスごと止めるなら systemctl --user stop betterframe-xp-sharpen
標準ライブラリだけ。Frame（aarch64 / Python 3）で動かす。
"""
import argparse
import glob
import json
import os
import signal
import subprocess
import sys
import time

HOME = os.path.expanduser('~')
MIN_PERCENT = 100
MAX_PERCENT = 200            # これを超える値は絶対に書かない（u8 は 256 以上で折り返す）
DEBUG_GLOB = '/sys/kernel/debug/dri/*/debug'
FILES = ('cac_sharpness_r', 'cac_sharpness_g')

# 状態コード（パネルが読む。数だけ）
ST_IDLE = 0          # 100 のまま（何も書いていない）
ST_OK = 1            # 書いて、読み戻しで確かめた
ST_WRITE_FAILED = 2  # 書けなかった（権限など）
ST_MISMATCH = 3      # 書いたが、読み戻すと違う（書き直し中）
ST_FIGHTING = 4      # ドライバーに何度も戻された。手を引いている
ST_DPU_ERROR = 5     # dmesg に新しい dpu error。100 に戻して止まっている
ST_NO_PANEL = 6      # パネルが動いていない。100 に戻している
ST_NO_DEBUGFS = 7    # debugfs の 2 つのファイルが見つからない・読めない

DEFAULTS = {
    'poll_s': 0.25,          # params.conf を見る間隔
    'guard_s': 1.0,          # 値を読み戻す間隔（ドライバーが書き直したかを見る）
    'dmesg_s': 2.0,          # dmesg の dpu error を数える間隔
    'status_s': 1.0,         # 状態ファイルを書く間隔
    'panel_dead_s': 10.0,    # パネルの heartbeat がこれより古いと「動いていない」
    'fight_window_s': 60.0,  # 取り合いを数える窓
    'fight_max': 5,          # 窓の中で戻された回数がこれに達したら、手を引く
    'fight_pause_s': 30.0,   # 手を引く時間
    'retry_s': 2.0,          # 書き込みや読み戻しに失敗したときの再試行間隔
}


def clamp_percent(v):
    """params.conf の値を、書いてよい整数（100〜200）にする。壊れた値は 100。"""
    try:
        v = float(v)
    except (TypeError, ValueError):
        return MIN_PERCENT
    if v != v:                      # NaN
        return MIN_PERCENT
    return int(max(MIN_PERCENT, min(MAX_PERCENT, round(v))))


def target_from_params(p):
    return clamp_percent(p.get('hwSharpenPercent', MIN_PERCENT))


def params_path():
    env = os.environ.get('BETTERFRAME_XP_PARAMS')
    if env:
        return env
    xdg = os.environ.get('XDG_CONFIG_HOME')
    base = xdg if xdg else os.path.join(HOME, '.config')
    return os.path.join(base, 'betterframe-xp', 'params.conf')


def runtime_dir():
    return os.path.join(os.environ.get('XDG_RUNTIME_DIR') or '/tmp', 'betterframe-xp')


def read_params(path):
    """params.conf の key = value を数で読む（# 以降はコメント）。読めなければ空。"""
    out = {}
    try:
        with open(path, encoding='utf-8') as f:
            for raw in f:
                line = raw.split('#', 1)[0]
                if '=' not in line:
                    continue
                k, v = line.split('=', 1)
                try:
                    out[k.strip()] = float(v.strip())
                except ValueError:
                    continue
    except OSError:
        pass
    return out


def write_status(path, d):
    """key = value の行で書く（パネルの readParams と同じ形）。一時ファイル → rename。"""
    try:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        tmp = path + '.tmp'
        with open(tmp, 'w', encoding='utf-8') as f:
            for k, v in d.items():
                f.write('%s = %s\n' % (k, v))
        os.replace(tmp, path)
    except OSError:
        pass


def now_str():
    t = time.time()
    return time.strftime('%F %T', time.localtime(t)) + ('.%03d' % int((t % 1) * 1000))


WORK_DIR = None


def log(msg):
    line = '%s %s\n' % (now_str(), msg)
    sys.stdout.write(line)
    sys.stdout.flush()
    if not WORK_DIR:
        return
    try:
        os.makedirs(WORK_DIR, exist_ok=True)
        p = os.path.join(WORK_DIR, 'log.txt')
        if os.path.exists(p) and os.path.getsize(p) > 512 * 1024:
            with open(p, 'rb') as f:
                f.seek(-256 * 1024, 2)
                tail = f.read()
            with open(p, 'wb') as f:
                f.write(tail[tail.find(b'\n') + 1:])
        with open(p, 'a', encoding='utf-8') as f:
            f.write(line)
    except OSError:
        pass


def load_json(path, default):
    try:
        with open(path, encoding='utf-8') as f:
            return json.load(f)
    except (OSError, ValueError):
        return default


def save_json(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    tmp = path + '.tmp'
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(data, f, indent=2)
    os.replace(tmp, path)


# ---------------------------------------------------------------- DPU の 2 つのファイル

class DebugFs(object):
    """cac_sharpness_r / _g の読み書き。ここだけが実機に触る。値は 100〜200 の整数しか書かない。"""

    def __init__(self, debug_dir=None):
        self.debug_dir = debug_dir

    def find(self):
        """2 つのファイルがあるディレクトリを返す（無ければ None）。"""
        if self.debug_dir and all(os.path.exists(os.path.join(self.debug_dir, n)) for n in FILES):
            return self.debug_dir
        if self.debug_dir:
            return None
        for d in sorted(glob.glob(DEBUG_GLOB)):
            if all(os.path.exists(os.path.join(d, n)) for n in FILES):
                self.debug_dir = d
                return d
        return None

    def read(self):
        """(r, g) を整数で返す。読めなければ None。"""
        d = self.find()
        if d is None:
            return None
        try:
            vals = []
            for n in FILES:
                with open(os.path.join(d, n), 'r') as f:
                    vals.append(int(f.read().strip()))
            return tuple(vals)
        except (OSError, ValueError):
            return None

    def write(self, percent):
        """r と g に percent を書く。範囲外は書かずに ValueError。書けなければ OSError。"""
        if not isinstance(percent, int) or percent < 0 or percent > MAX_PERCENT:
            raise ValueError('refused to write %r (0..%d only)' % (percent, MAX_PERCENT))
        d = self.find()
        if d is None:
            raise OSError('cac_sharpness files not found')
        for n in FILES:
            with open(os.path.join(d, n), 'w') as f:
                f.write('%d\n' % percent)


def dpu_error_count():
    """dmesg に出ている「dpu error」の行数。読めなければ None。"""
    try:
        r = subprocess.run(['dmesg'], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=10,
                           universal_newlines=True, errors='replace')
    except (OSError, subprocess.TimeoutExpired):
        return None
    if r.returncode != 0 and not r.stdout:
        return None
    return sum(1 for ln in r.stdout.splitlines() if 'dpu error' in ln)


def panel_alive_time(path):
    """パネルの heartbeat（time = 秒）。無ければ None。"""
    p = read_params(path)
    t = p.get('time')
    return t


# ---------------------------------------------------------------- 判断（実機に触らない）

class Controller(object):
    """目標の値・パネルの生死・dpu error・ドライバーの書き直しから、「いま何を書くか」を決める。
    実機の読み書きは dfs（DebugFs）が行い、時刻は呼ぶ側が渡す（試験しやすいように時計を持たない）。"""

    def __init__(self, cfg, dfs, now, dpu_count=None):
        self.cfg = cfg
        self.dfs = dfs
        self.target = MIN_PERCENT       # params.conf の希望（100〜200）
        self.panel_ok = False
        self.applied = None             # 今、私が書いてある値（100 を超えるときだけ意味がある）。None = 何も書いていない
        self.state = ST_IDLE
        self.readback = None            # 直近の読み戻し (r, g)
        self.reapplied = 0
        self.fight_times = []
        self.pause_until = 0.0
        self.blocked_until = 0.0
        self.touched = False            # 100 を超える値を書こうとした（書けたか分からない）ことがある。止めるとき、実際の値を見て戻す
        self.dpu_baseline = dpu_count   # 100 を超えて書く直前の dpu error の数（これより増えたら異常）
        self.dpu_now = dpu_count
        self.latched_target = None      # dpu error で止めたときの希望（これと同じ間は 100 のまま）
        self.last_error = ''

    # --- 入力
    def set_target(self, target, t):
        if target != self.target:
            log('hwSharpenPercent %d -> %d' % (self.target, target))
            if self.latched_target is not None and target != self.latched_target:
                log('target changed: dpu error latch released')
                self.latched_target = None
            self.target = target
            self.blocked_until = 0.0        # 値が変わったら、失敗の待ちを待たずに試す

    def set_panel(self, ok):
        if ok != self.panel_ok:
            log('panel %s' % ('running' if ok else 'NOT running: back to 100'))
        self.panel_ok = ok

    def above_100(self):
        """100 を超える値を、書いた（かもしれない）状態か。"""
        return self.touched or (self.applied is not None and self.applied > MIN_PERCENT)

    def set_dpu_count(self, n, t):
        """dmesg の dpu error の数。100 を超えて書いている間だけ、増えたら異常とみなす（それ以外の間に出たものは数え直す）。"""
        if n is None:
            return
        self.dpu_now = n
        if self.dpu_baseline is None or not self.above_100():
            self.dpu_baseline = n
            return
        if n > self.dpu_baseline and self.latched_target is None:
            log('NEW dpu error in dmesg (%d -> %d): back to 100 and stopped until the value changes' % (self.dpu_baseline, n))
            self.latched_target = self.target
            self.state = ST_DPU_ERROR
        if n > self.dpu_baseline:
            self.dpu_baseline = n              # 同じ数をまた数えない

    # --- 判断
    def wanted(self):
        """いま書きたい値（100 = 戻す）。"""
        if self.latched_target is not None:
            return MIN_PERCENT
        if not self.panel_ok:
            return MIN_PERCENT
        return self.target

    def _write_and_check(self, value, t):
        """value を書き、読み戻して確かめる。成功なら True。"""
        if value > MIN_PERCENT:
            self.touched = True
        try:
            self.dfs.write(value)
        except ValueError as e:                  # 範囲外は、ここで止める（呼ぶ側のバグ）
            self.last_error = str(e)
            self.state = ST_WRITE_FAILED
            log('REFUSED: %s' % e)
            self.blocked_until = t + self.cfg['retry_s']
            return False
        except OSError as e:
            self.last_error = str(e)
            self.state = ST_NO_DEBUGFS if 'not found' in str(e) else ST_WRITE_FAILED
            log('write failed (%d): %s' % (value, e))
            self.blocked_until = t + self.cfg['retry_s']
            return False
        rb = self.dfs.read()
        self.readback = rb
        if rb != (value, value):
            self.last_error = 'readback %s != %d' % (rb, value)
            self.state = ST_MISMATCH
            log('read back %s after writing %d' % (rb, value))
            self.blocked_until = t + self.cfg['retry_s']
            return False
        return True

    def step(self, t):
        """書くべきなら書く。何かしたら True。"""
        want = self.wanted()
        # 手を引いている間も、100 に戻すのは止めない（安全側）。止めるのは、100 を超える値を書き直すことだけ
        if want > MIN_PERCENT and t < self.pause_until:
            self.state = ST_FIGHTING
            return False
        if t < self.blocked_until:
            return False
        if want == MIN_PERCENT and not self.above_100():
            # 100 のままでよい。ドライバー（SteamVR のスライダー）の値を上書きしない
            if self.latched_target is not None:
                self.state = ST_DPU_ERROR
            elif not self.panel_ok and self.target > MIN_PERCENT:
                self.state = ST_NO_PANEL
            else:
                self.state = ST_IDLE
            return False
        if want == self.applied and self.state in (ST_OK, ST_IDLE):
            return False
        if want == MIN_PERCENT:
            cur = self.dfs.read()
            if cur is not None and max(cur) <= MIN_PERCENT:
                ok = True                        # もう 100 以下（ドライバーが書き直した）。上書きしない
                self.readback = cur
            else:
                ok = self._write_and_check(MIN_PERCENT, t)
            if ok:
                log('restored to 100 (%s)' % self._why_100())
                self.applied = None
                self.touched = False
                self.state = ST_DPU_ERROR if self.latched_target is not None else (
                    ST_NO_PANEL if (not self.panel_ok and self.target > MIN_PERCENT) else ST_IDLE)
                self.last_error = ''
            return True
        ok = self._write_and_check(want, t)
        if ok:
            log('applied %d (read back %s)' % (want, self.readback))
            self.applied = want
            self.state = ST_OK
            self.last_error = ''
        return True

    def _why_100(self):
        if self.latched_target is not None:
            return 'dpu error'
        if not self.panel_ok:
            return 'panel not running'
        return 'target is 100'

    def guard(self, t):
        """書いてあるはずの値が、ドライバーなどに書き換えられていないかを読み戻して見る。直したら True。"""
        if self.applied is None or self.applied <= MIN_PERCENT:
            return False
        rb = self.dfs.read()
        self.readback = rb
        if rb is None:
            self.state = ST_NO_DEBUGFS
            return False
        if rb == (self.applied, self.applied):
            if self.state == ST_MISMATCH:
                self.state = ST_OK
            return False
        # 書き換えられた（SteamVR の起動・スライダー操作など）
        self.fight_times = [x for x in self.fight_times if t - x < self.cfg['fight_window_s']]
        self.fight_times.append(t)
        log('value changed by someone else: %s (expected %d)' % (rb, self.applied))
        if len(self.fight_times) >= self.cfg['fight_max']:
            log('changed %d times in %.0f s: backing off for %.0f s' % (len(self.fight_times), self.cfg['fight_window_s'],
                                                                         self.cfg['fight_pause_s']))
            self.pause_until = t + self.cfg['fight_pause_s']
            self.fight_times = []
            self.state = ST_FIGHTING
            return False
        self.reapplied += 1
        self.applied = None                      # もう一度書かせる
        self.state = ST_MISMATCH
        self.blocked_until = 0.0
        return True

    def stop(self):
        """止まるとき。100 を超える値を書いたことがあり、いま実際に 100 を超えているなら、100 に戻す。戻せた（戻す必要がない）なら True。"""
        if not self.above_100():
            return True
        rb = self.dfs.read()
        if rb is not None and max(rb) <= MIN_PERCENT:
            self.applied = None
            return True                          # もう 100 以下（ドライバーが戻した）。上書きしない
        try:
            self.dfs.write(MIN_PERCENT)
        except (OSError, ValueError) as e:
            log('could not restore on stop: %s' % e)
            return False
        rb = self.dfs.read()
        log('stopping: restored to 100 (read back %s)' % (rb,))
        self.applied = None
        self.touched = False
        return rb == (MIN_PERCENT, MIN_PERCENT)

    def status(self, t):
        rb = self.readback if self.readback else (-1, -1)
        return {
            'time': int(t),
            'target': self.target,
            'wanted': self.wanted(),
            'applied': self.applied if self.applied is not None else MIN_PERCENT,
            'r': rb[0],
            'g': rb[1],
            'state': self.state,
            'reapplied': self.reapplied,
            'dpuErrors': max(0, (self.dpu_now or 0) - (self.dpu_baseline or 0)) if self.dpu_baseline is not None else 0,
            'pauseLeft': max(0, int(self.pause_until - t)),
        }


# ---------------------------------------------------------------- 全体の動き

def restore_from_state(dfs, state_path):
    """前の起動が 100 を超えたまま落ちていたら、100 に戻す。"""
    st = load_json(state_path, {})
    if not st.get('applied'):
        return
    rb = dfs.read()
    if rb is not None and rb != (MIN_PERCENT, MIN_PERCENT) and max(rb) > MIN_PERCENT:
        log('state says a value above 100 was left behind (now %s): restoring 100' % (rb,))
        try:
            dfs.write(MIN_PERCENT)
        except (OSError, ValueError) as e:
            log('could not restore: %s' % e)
            return
    save_json(state_path, {'applied': False})


def main_loop(args):
    global WORK_DIR
    ppath = args.params or params_path()
    WORK_DIR = os.path.join(os.path.dirname(ppath), 'hw-sharpen')
    state_path = os.path.join(WORK_DIR, 'state.json')
    rdir = args.runtime_dir or runtime_dir()
    spath = os.path.join(rdir, 'hw-sharpen')
    alive_path = os.path.join(rdir, 'panel-alive')
    cfg = dict(DEFAULTS)
    dfs = DebugFs(args.debug_dir)
    dfs_dir = dfs.find()
    log('start: params=%s debugfs=%s%s' % (ppath, dfs_dir or 'NOT FOUND', ' (dry-run)' if args.dry_run else ''))
    if args.dry_run:
        class DryFs(DebugFs):
            def write(self, percent):
                log('dry-run: would write %r' % (percent,))
        dfs = DryFs(args.debug_dir)
    restore_from_state(dfs, state_path)

    stop = {'v': False}

    def handler(signum, frame):
        stop['v'] = True
    signal.signal(signal.SIGTERM, handler)
    signal.signal(signal.SIGINT, handler)

    now = time.time()
    count = dpu_error_count()
    ctl = Controller(cfg, dfs, now, count)
    log('initial: dpu errors in dmesg=%s current=%s' % (count, dfs.read()))
    next_poll = next_guard = next_dmesg = next_status = 0.0
    last_sig = None
    saved_applied = False
    while not stop['v']:
        t = time.time()
        if t >= next_poll:
            next_poll = t + cfg['poll_s']
            try:
                st = os.stat(ppath)
                sig = (st.st_mtime_ns, st.st_size)
            except OSError:
                sig = None
            if sig != last_sig:
                last_sig = sig
                ctl.set_target(target_from_params(read_params(ppath)), t)
                next_status = 0.0
            alive = panel_alive_time(alive_path)
            ctl.set_panel(alive is not None and (t - alive) <= cfg['panel_dead_s'])
        if t >= next_dmesg:
            next_dmesg = t + cfg['dmesg_s']
            ctl.set_dpu_count(dpu_error_count(), t)
        elif ctl.wanted() > MIN_PERCENT and not ctl.above_100():
            ctl.set_dpu_count(dpu_error_count(), t)      # 書く直前に、基準の数を取り直す
        did = ctl.step(t)
        if t >= next_guard:
            next_guard = t + cfg['guard_s']
            if ctl.guard(t):
                did = True
        if did:
            next_status = 0.0
            applied_now = ctl.above_100()
            if applied_now != saved_applied and not args.dry_run:
                save_json(state_path, {'applied': applied_now, 'percent': ctl.applied})
                saved_applied = applied_now
        if t >= next_status:
            if ctl.readback is None or ctl.state == ST_IDLE:
                ctl.readback = dfs.read()           # 何も書いていなくても、いまの値を見せる
            write_status(spath, ctl.status(t))
            next_status = t + cfg['status_s']
        time.sleep(0.05)

    ok = ctl.stop()
    if ok and not args.dry_run:
        save_json(state_path, {'applied': False})
    write_status(spath, dict(ctl.status(time.time()), time=0))
    log('stopped')
    return 0


def restore_only(args):
    """ExecStopPost 用。100 を超えているなら 100 に戻す（ヘルパーが強制終了されたときの保険）。"""
    global WORK_DIR
    ppath = args.params or params_path()
    WORK_DIR = os.path.join(os.path.dirname(ppath), 'hw-sharpen')
    dfs = DebugFs(args.debug_dir)
    rb = dfs.read()
    if rb is None:
        print('cannot read the debugfs files (nothing to restore)')
        return 0
    if max(rb) <= MIN_PERCENT:
        print('already %s: nothing to do' % (rb,))
        return 0
    try:
        dfs.write(MIN_PERCENT)
    except (OSError, ValueError) as e:
        print('could not restore: %s' % e)
        return 1
    log('restore: %s -> 100 (read back %s)' % (rb, dfs.read()))
    print('restored to 100 (was %s)' % (rb,))
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--params', help='params.conf の場所（既定は betterframe-xp の params.conf）')
    ap.add_argument('--debug-dir', help='cac_sharpness_r / _g があるディレクトリ（試験用。既定は /sys/kernel/debug/dri/*/debug）')
    ap.add_argument('--runtime-dir', help='状態ファイルと panel-alive を置く場所（試験用）')
    ap.add_argument('--dry-run', action='store_true', help='値を書かず、書くはずの内容を記録だけする')
    ap.add_argument('--restore', action='store_true', help='100 を超えているなら 100 に戻して終わる（ExecStopPost 用）')
    args = ap.parse_args()
    if args.restore:
        return restore_only(args)
    return main_loop(args)


if __name__ == '__main__':
    sys.exit(main())
