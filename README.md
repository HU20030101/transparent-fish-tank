# 透明小鱼缸 · 桌面发光小鱼缸 DIY

一个放在桌上的透明发光小盒子：把一张贴了小磁铁的「FISH FOOD」卡片靠近盒子，屏幕上就掉鱼食，小鱼游过去吃。

两条路线，都包含 **固件代码 + 电脑模拟器 + 制作手册 + 购物清单**，不用会写代码也能照着做：

- **ESP32-C3 + 1.51 寸透明 OLED**（`固件/SmartFishTank`、`模拟器/`、`制作手册.html`、`送礼教程.md`）
- **ESP32-C3 + 1.8 寸彩屏 + 半透半反镜**（`分光棱镜版/`：利用 Pepper's Ghost 让鱼看起来悬在盒子中间，更漂亮）

另外还有一个 3D 打印「内胆支架」的生成脚本（`3D模型/make_model.py`），对应的 STL 和预览图也放在里面。

## 先看效果（不用花钱）

- 模拟器：双击 `模拟器/双击预览效果.bat`（需要 Python + `pip install pygame`），弹出 128×64 蓝点阵画面；点窗口 / 按空格撒鱼食，ESC 退出。想改鱼的数量、速度，改 `simulator.py` 最上面几行数字。
- 彩屏版：双击 `分光棱镜版/双击看动画.bat`（需要 PATH 里有 ffmpeg 的 ffplay），循环播放 `循环动画.mp4`；也可以直接用 `分光棱镜版/render_video.py` 重新生成（`python render_video.py --preview` 只出一张静态图）。

## 目录结构

| 路径 | 内容 |
|------|------|
| `固件/SmartFishTank/` | 透明 OLED 单色版固件（Arduino，ESP32-C3 + SSD1309） |
| `分光棱镜版/固件/ColorFishTank/` | 彩屏版固件（ESP32-C3 + ST7735） |
| `模拟器/` | 电脑上的像素风模拟器 |
| `分光棱镜版/` | 彩屏 + 半透明镜方案：动画生成脚本、固件、教程 |
| `3D模型/` | 内胆支架生成脚本与 STL |
| `制作手册.html` | 图形化制作手册（离线 HTML） |
| `送礼教程.md` / `分光棱镜版/制作教程.md` | 从零开始的图文步骤：买东西 → 接线 → 烧录 → 组装 |

## 依赖

- 模拟器 / 动画生成：Python 3，`pip install pygame`
- 3D 模型：Python 3，`pip install numpy trimesh`
- 固件：Arduino IDE + esp32 库（教程里有离线安装步骤）
- 看动画：ffmpeg（带 ffplay）

## 许可

MIT License
