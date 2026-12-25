# LearnOpenGL 4.2 · 用风车岛理解模板测试

**深度测试**比较片段深度和已存深度，解决前后遮挡。**模板测试**比较参考值和缓冲中保存的整数，决定这个位置能否继续绘制。两者可以同时开启。

## 先做三次观察

在项目根目录运行以下命令。第一次配置项目时先运行 `cmake --preset windows-msvc`。

```powershell
cmake --build --preset windows-msvc-debug --target CG_Lab
.\out\build\windows-msvc\Debug\CG_Lab.exe
```

左侧始终显示正常场景。右侧按下面的顺序观察。

| 操作 | 右侧画面 | 观察重点 |
|---|---|---|
| 启动后按 M | 黑白模板 | 白色表示 1，黑色表示 0。风车、岛和树属于同一个模型。栈桥、灯、倒影都没有写入模板 |
| 按空格 | 青色放大模型 | 第二次绘制用 `GL_ALWAYS`，原模型内外都能上色 |
| 再按空格 | 青色轮廓 | 第二次绘制用 `GL_NOTEQUAL`，原模型内部被拒绝 |

用 WASD、鼠标和滚轮改变视角，按 R 恢复相机。1、2、3 控制天光、提灯和聚光灯。按 Esc 退出。

## 跟着一帧读代码

在 [main.cpp](../src/main.cpp) 搜索 ① 到 ④。绘制倒影时关闭模板测试，避免倒影进入掩码。左右视口共用同一块缓冲，`glViewport` 不限制 `glClear` 的范围。

### ① 清零

创建窗口前请求 8 位模板缓冲。8 位可以表示 0 到 255，本实验只用 0 和 1。开启多重采样后，每个采样点都有自己的模板值，黑白模板边缘可能呈灰色。

```cpp
glClearStencil(0);     // 设置清除值，初始化时调用一次
glStencilMask(0xFF);   // 允许写入全部 8 位，清除也受写掩码影响
glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
```

### ② 绘制原模型并写 1

```cpp
glEnable(GL_STENCIL_TEST);
glStencilMask(0xFF);
glStencilFunc(GL_ALWAYS, 1, 0xFF);
glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
drawWindmill(view, eye);
```

`glStencilFunc` 决定能否通过。比较顺序为 `(参考值 & 比较掩码) 比较符 (已存值 & 比较掩码)`。例如 `GL_LESS` 表示左边小于右边。这里用 `GL_ALWAYS`，即使模板里已有 1 也继续做深度测试。

`glStencilOp` 决定何时修改模板，三个参数从左到右对应下表。

| 结果 | 本实验的操作 | 含义 |
|---|---|---|
| 模板失败 | `GL_KEEP` | 保留原值，片段被拒绝 |
| 模板通过、深度失败 | `GL_KEEP` | 保留原值，片段被遮挡 |
| 两者通过，或模板通过且未开启深度测试 | `GL_REPLACE` | 尝试写入参考值 1，实际写入哪些位由写掩码决定 |

### ③ 读取模板，画放大的模型

```cpp
glStencilMask(0x00);               // 禁止写模板，仍然可以比较
glDisable(GL_DEPTH_TEST);          // 本实验只让模板决定第二遍的颜色覆盖
glStencilFunc(GL_NOTEQUAL, 1, 0xFF);
// 绑定纯色着色器，围绕包围盒中心放大到 1.045 倍再画一次
windmill.draw(solid, enlarged);
```

假设从天空向风车叶片内部看过去，想象三个采样点。

| 采样点 | 模板值 | 放大模型覆盖它吗 | 最终结果 |
|---|---:|---|---|
| 远处天空 | 0 | 否 | 没有新片段，保留天空色 |
| 刚好超出叶片的外沿 | 0 | 是 | 1 ≠ 0，画青色 |
| 叶片内部且仍被放大模型覆盖 | 1 | 是 | 1 ≠ 1 不成立，保留叶片颜色 |

因此，**描边区域 = 放大模型覆盖的区域 − 原模型覆盖的区域**。模型缩放产生的轮廓宽度会随形状和距离变化，细长叶片附近可能不连续。

按 M 时，程序会用两个全屏矩形分别以 `GL_EQUAL` 比较 0 和 1，将通过的位置涂成黑色和白色。这样看到的就是当前写入的模板区域。

### ④ 恢复状态

恢复 `glStencilMask(0xFF)`、关闭模板测试并开启深度测试，再画栈桥和灯。第二遍关闭了深度测试，所以放大模型没有写入深度，栈桥仍按原风车的深度判断遮挡。

## 两个容易混淆的掩码

| 接口 | 控制对象 | 传 0 的结果 |
|---|---|---|
| `glStencilFunc(func, ref, mask)` 的第三个参数 | 比较时看哪些位 | 比较两边都变为 0，`GL_EQUAL` 总通过，`GL_NOTEQUAL` 总失败 |
| `glStencilMask(mask)` | 哪些位可以被改写 | 原模板值保持不变，模板比较仍会执行 |

**小练习** 把写入阶段的 `GL_REPLACE` 改为 `GL_KEEP`，重新构建。先预测按 M 会看到什么，再运行验证。因为整块模板都保持清零后的值，右侧模板会全黑，`GL_NOTEQUAL` 也会让整个放大模型通过。练习结束后记得改回去。
