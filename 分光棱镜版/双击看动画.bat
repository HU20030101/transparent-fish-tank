@echo off
chcp 936 >nul
cd /d "%~dp0"
ffplay -loop 0 -autoexit -window_title "透明小鱼缸 循环动画" "%~dp0循环动画.mp4"
