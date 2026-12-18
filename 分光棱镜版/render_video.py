"""
生成"透明小鱼缸"的彩色循环动画（黑底 · 发光像素风）
用于 分光棱镜(Pepper's Ghost) 方案：把这段视频放在屏幕里循环播放，
经 45° 半透半反镜反射，就得到悬浮在透明盒子里的彩色小鱼缸。

用法：
  python render_video.py            # 生成 循环动画.mp4
  python render_video.py --preview  # 只生成一张预览图 预览.png
"""

import pygame, os, sys, math, random, subprocess, shutil
os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
pygame.init()

# ---------------- 参数 ----------------
W = H = 720          # 输出分辨率（方形，适合放进方盒子）
FPS = 30
SECONDS = 10         # 循环时长
NUM_FISH = 3
MAX_FOOD = 26
GAP = 4              # 逻辑像素大小（720/4 = 180×180 点阵）
LW, LH = W // GAP, H // GAP

BLACK = (0, 0, 0)
FISH_C = (60, 200, 255)
FIN_C = (30, 150, 220)
FOOD_C = (255, 170, 40)
PLANT_C = (70, 235, 130)
BUBBLE_C = (150, 220, 255)

random.seed(7)

# ---------------- 逻辑网格画布 ----------------
canvas = pygame.Surface((LW, LH))
def px(x, y, c):
    x, y = int(x), int(y)
    if 0 <= x < LW and 0 <= y < LH:
        canvas.set_at((x, y), c)

def ellipse(cx, cy, rx, ry, c):
    for yy in range(-ry, ry + 1):
        for xx in range(-rx, rx + 1):
            if (xx * xx) / (rx * rx + .01) + (yy * yy) / (ry * ry + .01) <= 1:
                px(cx + xx, cy + yy, c)

def tri(p0, p1, p2, c):
    for y in range(min(p0[1], p1[1], p2[1]), max(p0[1], p1[1], p2[1]) + 1):
        xs = []
        for i in range(3):
            ax, ay = [p0, p1, p2][i]; bx, by = [p0, p1, p2][(i + 1) % 3]
            if ay == by: continue
            if min(ay, by) <= y < max(ay, by):
                xs.append(ax + (bx - ax) * (y - ay) / (by - ay))
        if xs:
            for x in range(int(min(xs)), int(max(xs)) + 1):
                px(x, y, c)

# ---------------- 实体 ----------------
class Fish:
    def __init__(self, idx=0):
        # 均匀铺开，避免全挤在顶部
        self.x = LW * (idx + 1) / (NUM_FISH + 1) + random.uniform(-10, 10)
        self.y = random.uniform(LH * 0.18, LH * 0.5)
        self.speed = random.uniform(0.5, 0.8)
        a = random.uniform(0, math.tau)
        self.vx = math.cos(a) * self.speed
        self.vy = math.sin(a) * self.speed * .5
        self.tail = random.uniform(0, 6)

fishes = [Fish(i) for i in range(NUM_FISH)]
foods = [dict(active=False, x=0, y=0, vy=0, age=0) for _ in range(MAX_FOOD)]
bubbles = [dict(x=random.uniform(4, LW-4), y=random.uniform(10, LH),
                vy=random.uniform(.2, .5), r=random.randint(0, 1)) for _ in range(14)]
plants = [dict(x=10 + i*(LW-20)//5 + random.randint(-6, 6),
               h=random.randint(30, 64), ph=random.uniform(0, math.tau)) for i in range(6)]

# 鱼食在循环中段自动撒下（模拟"喂食"），到结尾清空，方便无缝循环
FEED_AT = int(FPS * 2.5)

def draw_fish(f, right, tf):
    cx, cy = int(f.x), int(f.y); sgn = 1 if right else -1
    # 身体
    ellipse(cx, cy, 7, 4, FISH_C)
    # 背鳍/腹鳍
    ellipse(cx - sgn*1, cy - 4, 2, 2, FIN_C)
    ellipse(cx + sgn*2, cy - 4, 1, 1, FIN_C)
    ellipse(cx - sgn*1, cy + 4, 2, 1, FIN_C)
    # 尾巴
    s = 1 if tf == 0 else -1
    tri((cx - sgn*4, cy-2), (cx - sgn*11, cy-4+s), (cx - sgn*7, cy), FIN_C)
    tri((cx - sgn*4, cy+2), (cx - sgn*11, cy+4-s), (cx - sgn*7, cy), FIN_C)
    # 眼睛（挖黑）
    for dx in range(0, 2):
        for dy in range(-1, 1):
            px(cx + sgn*3 + (dx if right else -dx), cy + dy, BLACK)
    # 嘴
    px(cx + sgn*7, cy, BLACK)

def draw_plants(t):
    for p in plants:
        px0, py0 = p["x"], LH - 1
        for s in range(1, 7):
            yy = LH - (p["h"] * s // 6)
            sway = int(math.sin(t/7.0 + p["ph"] + s*.7) * (s/6.0) * 5)
            xx = p["x"] + sway
            # 线段
            steps = max(abs(xx-px0), abs(yy-py0)) or 1
            for k in range(steps+1):
                px(px0 + (xx-px0)*k/steps, py0 + (yy-py0)*k/steps, PLANT_C)
            px0, py0 = xx, yy
    # 石子
    for x in range(0, LW, 2):
        px(x, LH-1, (30, 90, 70))

def update(t):
    for f in fishes:
        f.vx += random.uniform(-1, 1)*0.05
        f.vy += random.uniform(-1, 1)*0.03
        if f.x < 8: f.vx += .12
        if f.x > LW-8: f.vx -= .12
        if f.y < 12: f.vy += .1
        if f.y > LH*0.74: f.vy -= .1
        best, bd = None, 60*60
        for fd in foods:
            if not fd["active"]: continue
            d2 = (fd["x"]-f.x)**2 + (fd["y"]-f.y)**2
            if d2 < bd: bd, best = d2, fd
        if best:
            dx, dy = best["x"]-f.x, best["y"]-f.y
            d = math.hypot(dx, dy) + .001
            f.vx += dx/d*.1; f.vy += dy/d*.1
            if d < 6:
                best["active"] = False
                for _ in range(2):
                    b = random.choice(bubbles)
                    b["x"], b["y"], b["vy"] = f.x, f.y, .5
        sp = math.hypot(f.vx, f.vy)
        mx, mn = f.speed*2.2, f.speed*.5
        if sp > mx: f.vx, f.vy = f.vx/sp*mx, f.vy/sp*mx
        elif sp < mn:
            if sp < 1e-3: f.vx, f.vy = f.speed, 0
            else: f.vx, f.vy = f.vx/sp*mn, f.vy/sp*mn
        f.x += f.vx; f.y += f.vy
        if f.x < 8: f.x, f.vx = 8, abs(f.vx)
        if f.x > LW-8: f.x, f.vx = LW-8, -abs(f.vx)
        if f.y < 12: f.y, f.vy = 12, abs(f.vy)
        if f.y > LH*.74: f.y, f.vy = LH*.74, -abs(f.vy)
        f.tail += .22 + abs(f.vx)*.4
    for fd in foods:
        if not fd["active"]: continue
        fd["y"] += fd["vy"]; fd["vy"] = min(fd["vy"]+.012, .9); fd["age"] += 1
        if fd["y"] > LH-8 or fd["age"] > 110: fd["active"] = False
    for b in bubbles:
        b["y"] -= b["vy"]
        if b["y"] < 4:
            b["y"] = LH + random.uniform(0, 10); b["x"] = random.uniform(4, LW-4)

def spawn_food():
    n = random.randint(12, 20); placed = 0
    for fd in foods:
        if placed >= n: break
        if not fd["active"]:
            fd["update"] = None
            fd["active"] = True; fd["x"] = random.uniform(16, LW-16)
            fd["y"] = random.uniform(4, 12); fd["vy"] = random.uniform(.25, .5); fd["age"] = 0
            placed += 1

def render_frame(t):
    canvas.fill(BLACK)
    # 水面
    for x in range(0, LW, 3):
        y = 3 + int(1.5*math.sin((x + t*0.9)/8.0))
        if (x//3) % 2 == 0: px(x, y, (40, 120, 180))
    draw_plants(t)
    # 气泡
    for b in bubbles:
        if 4 <= b["y"] < LH:
            for a in range(0, 360, 45):
                px(b["x"] + b["r"]*math.cos(math.radians(a)),
                   b["y"] + b["r"]*math.sin(math.radians(a)), BUBBLE_C)
    # 鱼食
    for fd in foods:
        if fd["active"]:
            x, y = int(fd["x"]), int(fd["y"])
            px(x, y, FOOD_C); px(x+1, y, FOOD_C); px(x-1, y, FOOD_C); px(x, y-1, FOOD_C)
    # 鱼
    for f in fishes:
        right = f.vx >= 0
        tf = int(f.tail) % 2
        draw_fish(f, right, tf)
    # 放大 + 发光
    big = pygame.transform.scale(canvas, (W, H))
    # 简易辉光：叠一层模糊
    glow = pygame.transform.smoothscale(pygame.transform.smoothscale(big, (LW, LH)), (W, H))
    glow.set_alpha(90)
    big.blit(glow, (0, 0), special_flags=pygame.BLEND_ADD)
    return big

def main():
    preview = "--preview" in sys.argv
    base = os.path.dirname(os.path.abspath(__file__))

    if preview:
        # 先甩掉顶部随机游动的开头，让鱼散开后再截图
        t = 0
        for _ in range(70): update(t); t += 1
        spawn_food()
        for _ in range(18): update(t); t += 1
        surf = render_frame(t)
        pygame.image.save(surf, os.path.join(base, "预览.png"))
        print("已保存 预览.png")
        return

    total = FPS * SECONDS
    tmpdir = os.path.join(base, "_frames")
    os.makedirs(tmpdir, exist_ok=True)
    t = 0
    for i in range(total):
        if i == FEED_AT:
            spawn_food()
        update(t); t += 1
        surf = render_frame(t)
        pygame.image.save(surf, os.path.join(tmpdir, f"f{i:04d}.png"))
        if i % 60 == 0:
            print(f"渲染 {i}/{total}")
    # 合成 mp4
    ff = shutil.which("ffmpeg")
    out = os.path.join(base, "循环动画.mp4")
    cmd = [ff, "-y", "-framerate", str(FPS), "-i", os.path.join(tmpdir, "f%04d.png"),
           "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "20", out]
    subprocess.run(cmd, check=True)
    shutil.rmtree(tmpdir, ignore_errors=True)
    print("完成:", out)

if __name__ == "__main__":
    main()
