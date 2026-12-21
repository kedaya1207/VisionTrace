# 四路 CPU 预览基准

在 Windows x64 的 MSVC 开发者终端中，从仓库根目录运行。需要 Qt 5.14.2、项目使用的 Tracy 0.11.1 客户端与同版本命令行工具、Python 3。将 tracy-capture.exe 所在目录加入当前终端 PATH。此目标不参与默认构建。

```powershell
cmake --preset local-relwithdebinfo
cmake --build --preset local-relwithdebinfo --target vtrace_cpu_baseline --parallel 4
$results = (New-Item -ItemType Directory -Path ('build/cpu-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))).FullName
$exe = (Resolve-Path build/relwithdebinfo/bin/vtrace_cpu_baseline.exe).Path
$env:TRACY_NO_SYSTEM_TRACING = '1'
$capture = Start-Process -FilePath tracy-capture.exe -WindowStyle Hidden -WorkingDirectory $results -ArgumentList '-a 127.0.0.1 -p 8086 -s 28 -o baseline.tracy' -PassThru
Push-Location $results
try {
    & $exe
    if ($LASTEXITCODE -ne 0) { throw "Benchmark failed ($LASTEXITCODE)" }
    if (!$capture.WaitForExit(14000) -or $capture.ExitCode -ne 0) { throw 'Capture failed' }
} finally {
    Pop-Location
    if (!$capture.HasExited) { $capture.Kill() }
}
python tests/bench/summarize.py $results
```

保持基准窗口可见，避免同时编译、跑测试或运行其他 Tracy 客户端。窗口为 1280×800，每路源为 1920×1080、NV12、60 FPS。预热约 5 秒，再按 GUI 定时器采样至少 20 秒。程序自动关闭。隐藏窗口、缺少绘制或逐帧缓存溢出会使采样失败。若提前手动关闭窗口，汇总脚本会拒绝不完整的数据。

- counts.csv 记录进程 CPU 累计时间、工作集和各通道计数。报告使用首尾差和实际时间间隔，CPU 按逻辑处理器数归一化。
- frames.csv 每行对应一次新提交的首次绘制。转换耗时按提交数平均，绘制耗时按新帧绘制数平均。延迟起点为填充后的采集时间戳，终点为 QPainter 结束。重复重绘不计入延迟样本。
- report.md 从全测量期的逐帧数据计算各路分位数。窗口统计按约一秒的区间刷新，累计计数包含预热。preview.png 在采样结束后生成。
- 用 Tracy Profiler 打开 baseline.tracy，选取 Measurement begin 和 Measurement end 之间的区间。父区间已经包含子区间的耗时。对比两次运行时需保持窗口尺寸、构建配置和采样条件一致。
