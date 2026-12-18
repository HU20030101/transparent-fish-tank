# -*- coding: utf-8 -*-
"""
透明小鱼缸（分光棱镜版）· 3D 内胆支架生成器
=====================================================
生成一个可 3D 打印的“内胆支架”，放进买的透明展示盒里：
  - 底部平台：把彩屏平躺在上面（有屏幕凹槽 + 出线缺口）
  - 两块 45° 侧板：卡住半透半反镜，形成 Pepper's Ghost 悬浮效果
  - 传感器小凹槽 + 走线孔

用法：
  python make_model.py
会在同目录生成：
  内胆支架.stl     ← 拿去切片打印
  内胆支架_预览.png  ← 先看形状对不对

【换尺寸】改下面 PARAMS 里的数字即可，全部单位是毫米(mm)。
   典型取值：
     BOX_INNER  = 透明盒的内空  (80,80,100) = 8×8×10cm
     SCREEN_W/D = 你的彩屏 PCB 外形尺寸（量一下，含排线先不算）
     MIRROR_W   = 半透半反镜宽度（镜子一般是 60×60 或更大，可大不可小）
"""

import numpy as np
import trimesh
from trimesh.creation import box
from trimesh.convex import convex_hull
import os

# ================= 参数（想换尺寸改这里）=================
BOX_INNER = (80.0, 80.0, 100.0)   # 透明盒内空 宽X 深Y 高Z
CLEAR     = 1.0                   # 支架与盒子内壁的间隙（每边）
PLAT_H    = 10.0                  # 底部平台厚度

SCREEN_W  = 62.0                  # 屏幕沉槽 宽（PCB 长边 + 2mm 余量）
SCREEN_D  = 44.0                  # 屏幕沉槽 深（PCB 短边 + 2mm 余量）
SCREEN_RECESS = 6.0               # 屏幕沉槽 深度

MIRROR_W  = 64.0                  # 镜子可用宽度（支架卡口宽度，略大于镜子）
MIRROR_B  = 50.0                  # 镜子沿斜面方向的长度
TILT_DEG  = 45.0                  # 镜面倾角（45° 是标准值，别改）

GUSSET_T  = 6.0                   # 两侧支撑板厚度
SLOT_T    = 3.6                   # 卡镜子的槽宽（镜子约 2mm，留点余量）

# ================= 计算 =================
bx, by, bz = BOX_INNER
plat_w = bx - 2 * CLEAR
plat_d = by - 2 * CLEAR
assert plat_w > plat_d * 0.0

theta = np.radians(TILT_DEG)
# 镜面在 y-z 平面的方向（从 后-低 指向 前-高）
dir_yz = np.array([-np.cos(theta), np.sin(theta)])  # (-1,1)/√2 当 45°
dir_yz /= np.linalg.norm(dir_yz)
# 法线（指向 后-上）
nrm_yz = np.array([dir_yz[1], -dir_yz[0]])  # 旋转90°

plat_top = PLAT_H

# 镜子中心：放在平台正上方，偏低一点，让虚像浮在盒中段
mirror_center = np.array([0.0, 0.0, 30.0])  # (x, y, z)

# 镜子两端在 y-z 上的端点
half_b = MIRROR_B / 2.0
p_lo = mirror_center[[1, 2]] - dir_yz * half_b   # 后-低端 (y,z)
p_hi = mirror_center[[1, 2]] + dir_yz * half_b   # 前-高端 (y,z)


def make_prism(x0, x1, tri_yz):
    """由 y-z 截面的三角形 + 沿 x 拉伸，做三棱柱。tri_yz: [(y,z),...3点]"""
    pts = []
    for x in (x0, x1):
        for (y, z) in tri_yz:
            pts.append((x, y, z))
    return convex_hull(np.array(pts))


# ---------- 1. 底部平台 ----------
platform = box(extents=(plat_w, plat_d, PLAT_H))
platform.apply_translation((0, 0, PLAT_H / 2.0))

# 屏幕沉槽（从顶面往下挖）
recess = box(extents=(SCREEN_W, SCREEN_D, SCREEN_RECESS))
recess.apply_translation((0, 0, PLAT_H - SCREEN_RECESS / 2.0))

# 出线缺口：从沉槽通到后侧，给排线走
cable = box(extents=(18, plat_d / 2, SCREEN_RECESS))
cable.apply_translation((0, plat_d / 4.0, PLAT_H - SCREEN_RECESS / 2.0))

# 传感器凹槽（前右，5x4x3）
sensor = box(extents=(6, 4, 3.2))
sensor.apply_translation((plat_w / 2 - 8, -plat_d / 2 + 6, PLAT_H - 1.6))
# 传感器走线孔（斜穿到底部）
sensor_hole = box(extents=(2.2, 2.2, PLAT_H))
sensor_hole.apply_translation((plat_w / 2 - 8, -plat_d / 2 + 6, PLAT_H / 2.0))

platform = trimesh.boolean.difference(
    [platform, recess, cable, sensor, sensor_hole], engine="manifold"
)

# 主机走线孔（后左角）
host_hole = trimesh.creation.cylinder(radius=4.0, height=PLAT_H + 2, sections=24)
host_hole.apply_translation((-plat_w / 2 + 10, plat_d / 2 - 10, PLAT_H / 2.0))
platform = trimesh.boolean.difference([platform, host_hole], engine="manifold")

# ---------- 2. 两侧 45° 支撑板 ----------
# 截面三角形：后-低点、前-低点、前-高点
back_low = p_lo                      # (y,z) 后低
front_hi = p_hi                      # (y,z) 前高
# 底边落在平台顶面：把两点都投影到 z=plat_top，再加一个前低点
tri = [
    (back_low[0], plat_top),         # 后-底（镜面低端下方落到平台）
    (front_hi[0], plat_top),         # 前-底
    (front_hi[0], front_hi[1] + 4),  # 前-顶（略高出镜前端，护住镜子）
]
gx_out = MIRROR_W / 2.0
gx_in = gx_out - GUSSET_T
gusset_R = make_prism(gx_in, gx_out, tri)
gusset_L = make_prism(-gx_out, -gx_in, tri)

body = trimesh.boolean.union([platform, gusset_R, gusset_L], engine="manifold")

# ---------- 3. 沿 45° 面挖出卡镜子的槽 ----------
# 用一块“镜子板”做刀，旋转 45° 后放到镜面位置，从两侧板里挖槽
cutter = box(extents=(MIRROR_W + 2, MIRROR_B, SLOT_T))
# 旋转：绕 x 轴 135°，使板子的长度方向对齐 dir_yz、厚度方向对齐法线
ang = np.radians(135.0)
R = trimesh.transformations.rotation_matrix(ang, [1, 0, 0])
cutter.apply_transform(R)
cutter.apply_translation((0, mirror_center[1], mirror_center[2]))

model = trimesh.boolean.difference([body, cutter], engine="manifold")
model.apply_translation((0, 0, 0))

# ================= 输出 =================
base = os.path.dirname(os.path.abspath(__file__))
stl_path = os.path.join(base, "内胆支架.stl")
model.export(stl_path)

ext = model.extents
print("已生成:", stl_path)
print("整体尺寸 (X,Y,Z) = %.1f x %.1f x %.1f mm" % (ext[0], ext[1], ext[2]))
print("是否水密(可打印) =", model.is_watertight)
print("体积 = %.0f mm^3" % model.volume)
print("三角面数 =", len(model.faces))

# ---------- 预览图 ----------
try:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from mpl_toolkits.mplot3d.art3d import Poly3DCollection

    fig = plt.figure(figsize=(7, 7), dpi=110)
    ax = fig.add_subplot(111, projection="3d")
    V = model.vertices
    F = model.faces
    tri_faces = V[F]
    # 简单按朝向着色，好看一点
    face_normals = model.face_normals
    base_c = np.array([0.25, 0.27, 0.30])
    light = np.array([0.4, -0.6, 0.7]); light /= np.linalg.norm(light)
    shade = np.clip(face_normals @ light, 0, 1) * 0.7 + 0.3
    cols = np.clip(base_c[None, :] * shade[:, None], 0, 1)
    pc = Poly3DCollection(tri_faces, facecolors=cols, edgecolors="none", alpha=0.96)
    ax.add_collection3d(pc)
    c = (V.max(0) + V.min(0)) / 2.0
    r = (V.max(0) - V.min(0)).max() / 2.0 * 1.15
    ax.set_xlim(c[0] - r, c[0] + r)
    ax.set_ylim(c[1] - r, c[1] + r)
    ax.set_zlim(c[2] - r, c[2] + r)
    ax.set_box_aspect((1, 1, 1))
    ax.view_init(elev=22, azim=-62)
    ax.set_axis_off()
    fig.tight_layout()
    png = os.path.join(base, "内胆支架_预览.png")
    fig.savefig(png, bbox_inches="tight", facecolor="white")
    print("已生成预览:", png)
except Exception as e:
    print("预览渲染跳过:", e)
