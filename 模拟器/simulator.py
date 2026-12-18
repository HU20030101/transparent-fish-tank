"""
透明小鱼缸 · 电脑模拟器
================================================
先在这里看到真机屏幕的效果（128×64 单色蓝点阵），满意了再买硬件。

喂食：把鼠标点进窗口 / 按一下空格 / 鼠标移进去，都会撒鱼食，小鱼游过去吃。
退出：按 ESC 或点窗口右上角 ×。

想改鱼的数量、速度：改下面“可调参数”的数字，保存重开即可。
"""

import pygame
import random
import math
import sys
import os

# ---------------- 可调参数 ----------------
NUM_FISH   = 4          # 鱼数量 3~6
FPS        = 20
MAX_FOOD   = 24
FISH_MIN_Y = 6
FISH_MAX_Y = 46
COLOR      = (95, 205, 255)   # 屏幕发光色（偏蓝）；想更绿可改 (120, 255, 180)
BG         = (2, 7, 13)       # 很深的水底蓝黑
SCALE      = 7                # 放大倍数
# ------------------------------------------

W, H = 128, 64

# ---------------- 画的是一条“参数化”小鱼 ----------------
def _ellipse(st, cx, cy, rx, ry):
    for yy in range(-ry, ry + 1):
        for xx in range(-rx, rx + 1):
            if (xx * xx) / (rx * rx + 0.01) + (yy * yy) / (ry * ry + 0.01) <= 1.0:
                st.add((cx + xx, cy + yy))

def _tri(st, p0, p1, p2):
    for y in range(min(p0[1], p1[1], p2[1]), max(p0[1], p1[1], p2[1]) + 1):
        xs = []
        for i in range(3):
            ax, ay = [p0, p1, p2][i]
            bx, by = [p0, p1, p2][(i + 1) % 3]
            if ay == by:
                continue
            if min(ay, by) <= y < max(ay, by):
                xs.append(ax + (bx - ax) * (y - ay) / (by - ay))
        if xs:
            for x in range(int(min(xs)), int(max(xs)) + 1):
                st.add((x, y))

def make_fish(right, tail_frame):
    """返回 (身体像素集合, 眼睛像素集合)，相对中心 (0,0)。"""
    P = set()
    _ellipse(P, 0, 0, 6, 3)                # 身体
    _ellipse(P, -1, -3, 2, 2)              # 背鳍
    _ellipse(P, 2, -3, 1, 1)
    _ellipse(P, -1, 3, 2, 1)               # 腹鳍
    s = 1 if tail_frame == 0 else -1       # 尾巴两帧
    _tri(P, (-4, -2), (-9, -3 + s), (-6, 0))
    _tri(P, (-4, 2), (-9, 3 + s), (-6, 0))
    mouth = {(6, 0)}
    eye = {(2, -1), (3, -1), (2, 0), (3, 0)}
    if not right:
        P = {(-x, y) for (x, y) in P}
        mouth = {(-x, y) for (x, y) in mouth}
        eye = {(-x, y) for (x, y) in eye}
    P -= mouth
    return P, eye

# 预生成 4 种组合：朝向 × 尾巴帧
SPRITES = {(r, f): make_fish(r, f) for r in (True, False) for f in (0, 1)}


class Fish:
    def __init__(self):
        self.x = random.uniform(20, W - 20)
        self.y = random.uniform(FISH_MIN_Y + 4, FISH_MAX_Y - 4)
        self.speed = random.uniform(0.55, 0.95)
        a = random.uniform(0, math.tau)
        self.vx = math.cos(a) * self.speed
        self.vy = math.sin(a) * self.speed * 0.5
        self.tail_t = random.uniform(0, 6)

class Food:
    __slots__ = ("active", "x", "y", "vy", "age")
    def __init__(self):
        self.active = False


def main():
    shot_mode = "--shot" in sys.argv
    if shot_mode:
        os.environ["SDL_VIDEODRIVER"] = "dummy"

    pygame.init()
    screen = pygame.display.set_mode((W * SCALE, H * SCALE))
    pygame.display.set_caption("透明小鱼缸 · 模拟器   （点鼠标/按空格 = 喂食，ESC 退出）")
    clock = pygame.time.Clock()
    canvas = pygame.Surface((W, H))
    font = pygame.font.SysFont("Microsoft YaHei", 16)

    fishes = [Fish() for _ in range(NUM_FISH)]
    foods = [Food() for _ in range(MAX_FOOD)]
    bubbles = [[random.uniform(4, W - 4), random.uniform(10, H),
                random.uniform(0.25, 0.55), random.randint(0, 1)] for _ in range(12)]
    plants = [[8 + i * (W - 16) // 5 + random.randint(-4, 4),
               random.randint(10, 22), random.uniform(0, math.tau)] for i in range(6)]

    def feed():
        n = random.randint(7, 12)
        placed = 0
        for fd in foods:
            if placed >= n:
                break
            if not fd.active:
                fd.active = True
                fd.x, fd.y = random.uniform(14, W - 14), random.uniform(2, 8)
                fd.vy, fd.age = random.uniform(0.25, 0.5), 0
                placed += 1

    t = 0
    mouse_in = False
    hint_left = 140          # 开头提示显示帧数
    running = True
    while running:
        for e in pygame.event.get():
            if e.type == pygame.QUIT:
                running = False
            elif e.type == pygame.KEYDOWN:
                if e.key == pygame.K_ESCAPE:
                    running = False
                elif e.key == pygame.K_SPACE:
                    feed(); hint_left = 0
            elif e.type == pygame.MOUSEBUTTONDOWN:
                feed(); hint_left = 0

        # 鼠标第一次移进窗口也喂一次
        inside = screen.get_rect().collidepoint(pygame.mouse.get_pos())
        if inside and not mouse_in:
            feed(); hint_left = 0
        mouse_in = inside

        # ---------- 更新鱼 ----------
        for f in fishes:
            f.vx += random.uniform(-1, 1) * 0.05
            f.vy += random.uniform(-1, 1) * 0.03
            if f.x < 8: f.vx += 0.12
            if f.x > W - 8: f.vx -= 0.12
            if f.y < FISH_MIN_Y: f.vy += 0.10
            if f.y > FISH_MAX_Y: f.vy -= 0.10

            best, bd = None, 55 * 55
            for fd in foods:
                if not fd.active:
                    continue
                dx, dy = fd.x - f.x, fd.y - f.y
                d2 = dx * dx + dy * dy
                if d2 < bd:
                    bd, best = d2, fd
            if best:
                dx, dy = best.x - f.x, best.y - f.y
                d = math.hypot(dx, dy) + 0.001
                f.vx += dx / d * 0.10
                f.vy += dy / d * 0.10
                if d < 5.0:
                    best.active = False
                    for _ in range(2):
                        b = random.choice(bubbles)
                        b[0], b[1], b[2] = f.x + random.uniform(-3, 4), f.y, 0.6

            sp = math.hypot(f.vx, f.vy)
            maxsp, minsp = f.speed * 2.2, f.speed * 0.5
            if sp > maxsp:
                f.vx, f.vy = f.vx / sp * maxsp, f.vy / sp * maxsp
            elif sp < minsp:
                if sp < 0.001:
                    f.vx, f.vy = f.speed, 0
                else:
                    f.vx, f.vy = f.vx / sp * minsp, f.vy / sp * minsp

            f.x += f.vx
            f.y += f.vy
            if f.x < 6: f.x, f.vx = 6, abs(f.vx)
            if f.x > W - 6: f.x, f.vx = W - 6, -abs(f.vx)
            if f.y < FISH_MIN_Y: f.y, f.vy = FISH_MIN_Y, abs(f.vy)
            if f.y > FISH_MAX_Y: f.y, f.vy = FISH_MAX_Y, -abs(f.vy)
            f.tail_t += 0.25 + abs(f.vx) * 0.4   # 游得快尾巴摆得快

        # ---------- 更新食物 ----------
        for fd in foods:
            if not fd.active:
                continue
            fd.y += fd.vy
            fd.vy = min(fd.vy + 0.01, 0.9)
            fd.age += 1
            if fd.y > H - 6:
                fd.vy = 0
            if fd.y > H - 4 or fd.age > 100:
                fd.active = False

        # ---------- 更新气泡 ----------
        for b in bubbles:
            b[1] -= b[2]
            if b[1] < 4:
                b[1] = H + random.uniform(0, 10)
                b[0] = random.uniform(4, W - 4)

        t += 1
        if hint_left > 0: hint_left -= 1

        # ================= 绘制到 128×64 画布 =================
        canvas.fill(BG)

        def px(x, y):
            if 0 <= x < W and 0 <= y < H:
                canvas.set_at((int(x), int(y)), COLOR)

        def line(x0, y0, x1, y1):
            x0, y0, x1, y1 = int(x0), int(y0), int(x1), int(y1)
            dx, dy = abs(x1 - x0), -abs(y1 - y0)
            sx = 1 if x0 < x1 else -1
            sy = 1 if y0 < y1 else -1
            err = dx + dy
            while True:
                px(x0, y0)
                if x0 == x1 and y0 == y1:
                    break
                e2 = 2 * err
                if e2 >= dy: err += dy; x0 += sx
                if e2 <= dx: err += dx; y0 += sy

        # 水面
        for x in range(0, W, 4):
            y = 1 + int(1.2 * math.sin((x + t * 0.9) / 7.0))
            if (x // 4) % 2 == 0:
                px(x, y)
        # 水草
        for bx, h, ph in plants:
            px0, py0 = bx, H - 1
            for s in range(1, 5):
                yy = H - (h * s // 4)
                sway = int(2.0 * math.sin(t / 6.0 + ph + s) * (s / 4.0) * 3)
                xx = bx + sway
                line(px0, py0, xx, yy)
                px0, py0 = xx, yy
        for x in range(0, W, 3):
            px(x, H - 1)
        # 气泡
        for bx, by, _, r in bubbles:
            if 2 <= by <= H:
                for a in range(0, 360, 40):
                    px(bx + r * math.cos(math.radians(a)), by + r * math.sin(math.radians(a)))
        # 鱼食
        for fd in foods:
            if fd.active:
                x, y = int(fd.x), int(fd.y)
                px(x, y); px(x + 1, y); px(x - 1, y); px(x, y - 1)
        # 鱼（像素精灵）
        for f in fishes:
            right = f.vx >= 0
            tail_frame = 0 if int(f.tail_t) % 2 == 0 else 1
            body, eye = SPRITES[(right, tail_frame)]
            cx, cy = int(f.x), int(f.y)
            for (dx, dy) in body:
                px(cx + dx, cy + dy)
            for (dx, dy) in eye:
                if 0 <= cx + dx < W and 0 <= cy + dy < H:
                    canvas.set_at((cx + dx, cy + dy), BG)   # 眼睛留空
        # 四角高光
        for (cx, cy) in ((1, 1), (W - 2, 1), (1, H - 2), (W - 2, H - 2)):
            px(cx, cy)

        # 放大绘制
        screen.fill((0, 0, 0))
        pygame.transform.scale(canvas, (W * SCALE, H * SCALE), screen)

        # 开头提示
        if hint_left > 0 and not shot_mode:
            msg = font.render("点一下鼠标 / 按空格 = 喂食", True, (120, 180, 220))
            screen.blit(msg, (14, H * SCALE - 30))

        pygame.display.flip()
        clock.tick(FPS)

        # 截图模式
        if shot_mode:
            if t == 150:
                feed()
            if t == 175:
                out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "预览效果.png")
                pygame.image.save(screen, out)
                print("已保存预览:", out)
                running = False

    pygame.quit()


if __name__ == "__main__":
    main()
