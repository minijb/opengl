# CG_Lab 使用与原理 01 · 从顶点到像素

**为什么只写了红、绿、蓝三个顶点，屏幕中央却出现了 RGB 为 (76, 77, 102) 的像素？** 这是本课示例在这台机器上的实测结果。我们从一行 `mesh.draw()` 出发，沿着顶点数据、着色器和帧缓冲找到这三个数字，再倒过来看哪些工作可以只做一次。

第一次学时，建议打开 [完整示例](examples/triangle.cpp)，先运行，再读第 2～6 节。复习时可以先做第 8 节的实验和第 9 节的自测，遇到解释不清的地方再回到源码。

## 1. 先运行，不改当前的光照场景

[示例工程](examples/CMakeLists.txt) 单独编译 `triangle.cpp` 和仓库的 `src/window.cpp`，直接包含现有的 `include/`。GLSL 放在 C++ 原始字符串里，便于同时查看数据与接口。主工程仍以 [src/main.cpp](../src/main.cpp) 为入口。

在仓库根目录打开 PowerShell。下面的命令沿用项目的 Windows、VS 2022、x64 和 vcpkg 环境。如果第一次使用项目，先执行 `cmake --preset windows-msvc` 生成依赖目录。

```powershell
$deps = "$PWD/out/build/windows-msvc/vcpkg_installed/x64-windows"
cmake -S docs/examples -B out/lesson01 -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=$deps"
cmake --build out/lesson01 --config Debug
$env:PATH = "$deps/debug/bin;$env:PATH"
& ./out/lesson01/Debug/triangle.exe
```

你应该看到深色背景上的渐变三角形，左下红、右下绿、上方蓝。按 Esc 退出。打开新终端后要重新设置 `$deps` 和 `$env:PATH`，以便程序找到 Debug 版 GLFW 动态库。

同一程序还可以只画一帧并读回像素。在未修改示例时运行下面两行。

```powershell
& ./out/lesson01/Debug/triangle.exe --check
$LASTEXITCODE
```

退出码 0 表示通过。1、2、3 分别对应 GLFW、窗口、着色器程序或必需的 `model` 位置失败。4 表示帧缓冲没有可读尺寸。5 表示发生 GL 错误或颜色超出预期。检查模式依赖图形驱动能提供隐藏窗口的默认帧缓冲。若平台不支持，可用普通窗口观察。

## 2. 先找出每份状态的主人

把示例中的检查和输入处理暂时折叠，执行顺序就很短。下面是阅读提纲，完整定义和错误处理见 [triangle.cpp](examples/triangle.cpp)。

```cpp
tutorial::GlfwContext glfw;
tutorial::Window window{"Triangle", 640, 640};
const gl::Program program{vertexSource, fragmentSource};
// 用顶点数组和属性描述创建 mesh
gl::Transform object;
program.use();
program.setMat4("model", object.modelMatrix());

while (!window.shouldClose()) {
    glClear(GL_COLOR_BUFFER_BIT);
    mesh.draw();
    window.swapBuffers();
    window.pollEvents();
}
```

这里 `gl` 是 `tutorial::gl` 的别名。窗口类在 `tutorial` 下。先看 `draw()` 没有接收哪些参数，再找它们保存在哪里。

| 问题 | 状态保存位置 | 在哪里设置 |
|---|---|---|
| 从哪些字节读取位置和颜色？ | VBO 保存字节，VAO 保存属性格式和来源 | [Mesh 构造函数](../include/gl_mesh.hpp) |
| 使用哪段 GLSL？ | 当前上下文记录正在使用的 Program | [Program::use](../include/gl_program.hpp) |
| 这次使用哪一个模型矩阵？ | 已链接 Program 的普通 uniform | `program.setMat4("model", ...)` |
| 画几个顶点、拼成什么？ | Mesh 保存数量，调用时传入图元类型 | `mesh.draw()` 默认使用 `GL_TRIANGLES` |
| 写到哪里、映射到多大区域？ | 当前绘制帧缓冲和视口 | 本例用窗口默认帧缓冲，[Window](../src/window.cpp) 设置视口 |

由此可预测一个常见错误。如果先用程序 A 设置矩阵，然后切到 B，再调用 `mesh.draw()`，Mesh 会绑定自己的 VAO，**不会帮你切回 A**。绘制会使用 B 的着色器和 B 的 uniform。

### 从提交到显示

```text
CPU 侧  选择程序 → 写 uniform → 绑定 VAO → 提交 draw
                                           │
GPU 侧  读取属性 → 顶点着色 → 图元组装和裁剪 → 透视除法和视口映射
                                              ↓
窗口显示 ← 交换缓冲 ← 帧缓冲写入 ← 片段处理与测试 ← 光栅化及插值
```

这是理解数据依赖的简图。硬件可以并行工作，也可能提前执行部分测试。`draw()` 返回时，CPU 通常可以继续提交命令；要让 CPU 立即得到指定像素，驱动需要等相关绘制完成。这正是示例把 `glReadPixels` 限制在检查模式的原因。

## 3. 为什么先创建 Window，最后才销毁它

### 三个容易混淆的步骤

1. [GlfwContext](../src/window.cpp) 调用 `glfwInit()`，建立 GLFW 的运行环境。这时还没有供绘制使用的窗口上下文。
2. `Window` 请求 OpenGL 3.3 Core，创建 GLFW 窗口，并调用 `glfwMakeContextCurrent` 让当前线程使用它。当前程序和 VAO 等绑定都与上下文有关。
3. GLAD 经 `glfwGetProcAddress` 加载可调用的函数入口。之后才能可靠地调用 `glCreateProgram`、`glGenBuffers` 等函数。窗口再根据帧缓冲的像素尺寸调用 `glViewport`，并注册尺寸变化回调。

为什么查询帧缓冲大小？在高 DPI 屏幕上，窗口的逻辑宽度和实际像素宽度可能不同。视口和像素读回都使用像素坐标。改变窗口宽高比后，本例三角形会跟着拉伸，因为这里没有像 [主程序](../src/main.cpp) 那样使用带宽高比的透视矩阵。

### 沿着一个 Buffer 读懂 RAII 和 CRTP

阅读顺序为 [Buffer](../include/gl_buffer.hpp) → [GLObject](../include/gl_object.hpp) → [Mesh](../include/gl_mesh.hpp)。在有效上下文中推演这几行。

```cpp
gl::Buffer a;                 // glGenBuffers 取得一个名字
const GLuint name = a.handle();
gl::Buffer b = std::move(a);  // b 接管，a.handle() 变成 0
gl::Buffer c{gl::NoCreate};   // 暂时没有 GL 名字
c = std::move(b);             // 现在只有 c 负责释放 name
```

`GLuint` 是整数名字。复制整数并不会复制缓冲区内容。若两个拥有者都负责释放同一个名字，生命周期就会失控。基类删除了拷贝操作，移动构造用 `std::exchange(other.id_, 0)` 取走旧值并清空来源。移动赋值还会先释放目标原来持有的资源。

`Buffer : GLObject<Buffer>` 让基类在编译时知道派生类型。析构走 `~GLObject() → reset() → Derived::destroy(id_)`，对 Buffer 最后一步就是 `glDeleteBuffers`。这就是本项目使用 CRTP 的地方。它统一了所有权规则，删除函数由类型决定，无需运行时虚分派。RAII 主要解决正确性和早退清理，不能据此推断帧率。

| 操作 | 谁负责最终删除 | 典型用途 |
|---|---|---|
| `a.handle()` | 仍由 a 负责 | 临时借用整数名字 |
| `a.release()` | 接收该名字的调用者 | 向外移交所有权 |
| `Buffer::wrap(id)` | 返回的新对象 | 接管已明确移交的名字 |
| `a.reset()` | a 立即发出删除请求并清零 | 提前释放 |

不要把 `a.handle()` 直接交给另一个拥有者 `wrap()`。还要区分“发出删除请求”和“驱动立刻回收全部存储”，后者要考虑其他引用和已提交的命令。

局部对象按构造逆序析构。本例先释放 Mesh 和 Program，再销毁窗口，最后终止 GLFW。若把一个持有 GL 资源的对象放到全局作用域，构造可能早于上下文建立，析构也可能晚于窗口销毁。纯 CPU 的 `Transform` 没有这项依赖。

## 4. 手算一次顶点读取

### 从 float 数组到属性表

```cpp
constexpr float vertices[] = {
    -0.75f, -0.5f,   1.f, 0.f, 0.f,
     0.75f, -0.5f,   0.f, 1.f, 0.f,
     0.00f,  0.75f,  0.f, 0.f, 1.f,
};
constexpr GLsizei stride = 5 * sizeof(float);
const gl::Mesh mesh{vertices, sizeof(vertices), {
    {0, 2, stride, 0},
    {1, 3, stride, 2 * sizeof(float)},
}};
```

`Mesh::Attribute` 的顺序是 `{index, size, stride, offset}`。前两个数分别表示 GLSL 的 location 和分量数，后两个数都以字节为单位。在当前平台一个 float 占 4 字节。

| 顶点编号 i | location 0 的 xy | location 1 的 rgb | 下一顶点起点 |
|---:|---|---|---:|
| 0 | 字节 0～7 | 字节 8～19 | 20 |
| 1 | 字节 20～27 | 字节 28～39 | 40 |
| 2 | 字节 40～47 | 字节 48～59 | 60，已到数组末尾 |

第 i 个顶点的属性起点为 `i × stride + offset`。例如第二个顶点的绿色分量位于 `1 × 20 + 8 + 4 = 32` 字节，即 `vertices[8]`。数组共 60 字节，Mesh 算出 `60 / 20 = 3` 个顶点。若把数组传入接收 `const float*` 的函数，再对那个指针取 `sizeof`，得到的将是指针大小，原数组长度需要另传。

### VAO 怎么记住 VBO

对照 [gl_mesh.hpp](../include/gl_mesh.hpp)、[gl_buffer.hpp](../include/gl_buffer.hpp) 和 [gl_vertex_array.hpp](../include/gl_vertex_array.hpp)，忽略对象创建和重复绑定，本例构造时的关键操作等价于以下代码。

```cpp
glBindVertexArray(vao);
glBindBuffer(GL_ARRAY_BUFFER, vbo);
glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
glEnableVertexAttribArray(0);
glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, nullptr);
glEnableVertexAttribArray(1);
glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride,
                      reinterpret_cast<const void*>(2 * sizeof(float)));
glBindVertexArray(0);
```

`glBufferData` 建立缓冲区数据存储并复制初始数据。调用返回后可以复用源数组。直接修改 CPU 数组不会更新 VBO。`GL_STATIC_DRAW` 给驱动提供“少改、多画”的使用提示，后续仍可显式更新。

关键时刻是调用 `glVertexAttribPointer`。它把当时绑定在 `GL_ARRAY_BUFFER` 的缓冲区记作该属性的来源，同时记录格式、步长和偏移。最后一个参数在此路径下表示缓冲区内部的字节偏移。之后绑定另一个 VBO 不会改写已有属性的来源。下一帧只需绑定 VAO 并绘制，顶点数据与格式都可复用。

**EBO 的规则不同。** `GL_ELEMENT_ARRAY_BUFFER` 的绑定直接属于当前 VAO。还绑定着网格 VAO 时把 EBO 解绑，会移除该 VAO 的索引来源。这也是 Mesh 在设置完索引后先解绑 VAO 的原因。

### 何时使用索引

把一个矩形分成两个三角形，按左下、右下、右上、左上的顺序准备四个顶点。可以直接用下面的片段替换示例里的顶点和 Mesh 定义。

```cpp
constexpr float vertices[] = {
    -0.6f, -0.6f, 1.f, 0.f, 0.f,
     0.6f, -0.6f, 0.f, 1.f, 0.f,
     0.6f,  0.6f, 0.f, 0.f, 1.f,
    -0.6f,  0.6f, 1.f, 1.f, 0.f,
};
constexpr GLushort indices[] = {0, 1, 2, 2, 3, 0};
constexpr GLsizei stride = 5 * sizeof(float);
const gl::Mesh mesh{vertices, sizeof(vertices), indices, sizeof(indices),
                    GL_UNSIGNED_SHORT, {{0, 2, stride, 0}, {1, 3, stride, 8}}};
```

展开存放需要 `6 × 20 = 120` 字节。索引版需要 `4 × 20 + 6 × 2 = 92` 字节。两者都只调用一次 draw。索引还可能让硬件复用顶点着色结果，具体收益取决于索引顺序、硬件和着色开销。若顶点完全不能共享，索引会额外占用空间。

为什么项目中的 [立方体](../include/gl_cube.hpp) 不能简单缩成 8 个顶点？同一个角属于三个面，面法线不同，UV 也可能不同。一个索引会同时选择所有启用的逐顶点属性。按每面 4 个顶点计算，硬边立方体通常能用 24 组属性和 36 个索引表达。当前项目直接存 36 组属性，未创建 EBO。

## 5. Program 怎样把字节变成有意义的坐标

### 编译、链接、选择程序是三件事

[Shader 与 Program](../include/gl_program.hpp) 分工如下。

1. `Shader` 把单一阶段的 GLSL 交给驱动编译。写错变量名或语法时，看 `Shader compilation failed` 后的阶段与日志。
2. `Program` 附加顶点和片段 Shader，链接并检查阶段接口。例如本例顶点阶段输出 `out vec3 vertexColor`，片段阶段使用同名的 `in vec3 vertexColor`。若后者改成 vec4 且相应表达式仍能编译，链接会因接口类型冲突而失败。
3. 链接成功后可分离并释放临时 Shader。链接结果由 Program 持有。`use()` 选择当前程序，无需重新编译。项目的 `fromFiles()` 在此前多了读取两个文本文件的步骤。

看见黑屏时先区分三个问题。程序是否链接成功？目标程序是否处于当前状态？需要的 uniform 是否存在？示例用 `!program || program.uniform("model") < 0` 提前发现其中两种错误。

### 追踪一次 setMat4

```cpp
program.use();
program.setMat4("model", object.modelMatrix());
```

- `assertCurrent()` 在 Debug 下读取 `GL_CURRENT_PROGRAM`，核对它与对象句柄是否一致。Release 下不能依赖这个断言代替 `use()`。
- `uniform("model")` 先查该程序的 `unordered_map`。首次看见名字时调用 `glGetUniformLocation`，并缓存结果。不同程序中的同名字段可能有不同的位置。顶点输入的 `layout(location=0)` 与 uniform 位置也是两套编号。
- `glUniformMatrix4fv(location, 1, GL_FALSE, glm::value_ptr(value))` 写入一个 4×4 浮点矩阵。这里的 1 表示矩阵个数，`GL_FALSE` 表示不做转置，与本项目 GLM 的默认列主序存储相配。

如果名字拼错，或者字段没有影响最终结果而被优化掉，位置可能为 -1。对 -1 的 uniform 写入会被忽略。缓存中也会留下这个结果，所以“程序没有报错”不足以证明参数已经写入。调试必需参数时应像示例那样单独检查位置。

### 为什么默认变换能看到三角形

[Transform](../include/gl_transform.hpp) 默认位置和旋转为零，缩放为一，因此 `model` 是单位矩阵。顶点着色器执行

```glsl
gl_Position = model * vec4(position, 0.0, 1.0);
```

以左下角为例，输出裁剪坐标 `(-0.75, -0.5, 0, 1)`。在 OpenGL 默认裁剪约定下，三个分量都落在 `[-w, w]` 内。除以 w 得到标准化设备坐标 NDC。这里每个顶点的 w 都为 1，所以 x、y 不变。视口左下角为原点时，有

```text
x_window = (x_ndc + 1) × width  / 2
y_window = (y_ndc + 1) × height / 2
```

在 640 × 640 的帧缓冲里，三个顶点分别落在 (80, 160)、(560, 160)、(320, 560)。试着把 `object.position.x` 设成 0.25，再上传矩阵。三角形向右移动 80 像素，因为宽度 640 对应的是 2 个 NDC 单位。

### 从二维示例过渡到三维场景

对照 [实际顶点着色器](../shader/0.test_min/1.cast_spot_light.vs)，项目中还有两个矩阵。

```text
局部坐标 ── model ──▶ 世界坐标 ── view ──▶ 观察坐标 ── projection ──▶ 裁剪坐标
```

使用列向量时，`projection * view * model * p` 从右向左作用。Transform 内部组合为 `T × Rx × Ry × Rz × S`。例如点 (1, 0, 0) 先沿 X 缩放 2 倍，再绕 Z 轴旋转 90°，最后沿 X 平移 3，得到 (3, 2, 0)。如果先平移再旋转，平移向量也会被旋转，物体可能绕世界原点转。

主程序还要在世界空间计算光照。位置通过 `model` 变换，法线使用线性部分的逆转置。设原切向量 t 与法线 n 满足 `nᵀt = 0`，缩放旋转矩阵为 A。切向量成为 At 后，令新法线为 `(A⁻¹)ᵀn`，点积就等于 `nᵀA⁻¹At = 0`。这解释了非均匀缩放下直接乘 A 为什么会错，也解释了为何要避免不可逆的零缩放。片段着色器还需将插值后的法线重新归一化。

## 6. 亲手算出中心像素

示例把顶点的 RGB 传给 `vertexColor`，片段着色器只写 `vec4(vertexColor, 1.0)`。中间的渐变来自光栅化时的插值。先用底边和高度求权重，再算实际采样点。

```text
                    C (0, 0.75) 蓝
                       /   \
                      /  P  \
                     /       \
      A (-0.75, -0.5) ─────── B (0.75, -0.5)
            红                     绿
```

对几何位置 P = (0, 0)，求三个权重 a、b、c，使得 `P = aA + bB + cC` 且 `a + b + c = 1`。这组数叫重心坐标。三角形内部三个权重都为正。

1. 从底边到 P 的高度是 0.5，三角形总高是 1.25，因此 `c = 0.5 / 1.25 = 0.4`。
2. P 位于左右对称轴，`a = b = (1 - c) / 2 = 0.3`。
3. 三个顶点分别是纯红、纯绿和纯蓝。加权得到 `(0.3, 0.3, 0.4)`。换成 8 位通道就是 `(76.5, 76.5, 102)`。**屏幕中心恰好在对称轴上，但没有落在三角形重心上。**

为什么实测红色 76、绿色 77？偶数宽高的图像中，几何中心位于四个像素交界处。`glReadPixels(320, 320, ...)` 选择的像素在默认单采样下中心为 (320.5, 320.5)，略偏右上。把它代回视口逆变换。

```text
x = y = 2 × 320.5 / 640 - 1 = 0.0015625
c = (y + 0.5) / 1.25        = 0.40125
b - a = x / 0.75             ≈ 0.0020833
a + b = 1 - c                = 0.59875
(a, b, c) × 255              ≈ (76.08, 76.61, 102.32)
```

舍入得到 **(76, 77, 102)**，与本机检查结果一致。不同帧缓冲大小、颜色格式和量化可能造成小差异，示例给每个通道留了 4 级容差。

**换成透视投影还可以这样算吗？** 默认 `smooth` 插值要考虑各顶点裁剪坐标的 w。若屏幕空间重心权重是 a、b、c，某一属性的值为 f，则

```text
       a × fA / wA + b × fB / wB + c × fC / wC
f(P) = ─────────────────────────────────────────
              a / wA + b / wB + c / wC
```

本例三个 w 相等，公式化简为刚才的加权和。倾斜的三维表面上各顶点深度不同，透视校正能让 UV 跟随物体表面。以后学习纹理时，可以比较默认插值和 `noperspective` 的效果。

## 7. 怎样判断一项优化是否值得做

从示例出发，每次只增加一个变量。下表假定所有三角形共享一套几何与程序，逐个提交绘制。

| 场景 | 初始化期间 | 每帧最直接的更新策略 | 原因 |
|---|---|---|---|
| 一个静态三角形 | 创建 Mesh，绑定程序，写一次 model | 只清屏、绘制、交换和处理事件 | 程序、几何、矩阵都没换 |
| 一个旋转三角形 | 同一份 Mesh 和 Program | 更新角度并写一次 model | 位置可由顶点着色器计算，VBO 内容不变 |
| 两个静态三角形 | 可预先算好两个矩阵 | 写入 A 的 model 并画 A，再写 B 的并画 B | 同一个 uniform 一次只保存一个矩阵 |
| 两种着色器 | 分别链接，分别设置常量 | 以程序分批，每批开始时绑定 | uniform 与位置缓存都归各自的 Program |

### 对照真实项目的 40 个立方体

[主循环](../src/main.cpp) 有 40 个箱子和一个白色灯泡标记。旧版每次写 uniform 前都调用 `use()`，当前由外层决定何时切换。

```text
旧版每帧绑定 = 聚光灯 10 + 相机与投影 3 + 材质 40×3 + 模型 40 + 灯泡 3 = 176
当前每帧绑定 = 物体程序 1 + 灯泡程序 1 = 2
当前每帧绘制 = 物体 40 + 灯泡 1 = 41
```

这里有四种相互独立的优化，不能混为一谈。

| 做法 | 省去的工作 | 仍需付出的成本 |
|---|---|---|
| 缓存 uniform location | 重复向驱动按名字查询位置 | 字符串和哈希表查找，实际写值 |
| 固定材质移到循环外 | 每帧 120 次材质 uniform 调用 | 初始化写 3 个值，后续保持贴图绑定正确 |
| 按程序分批 | 重复调用 `glUseProgram` | 每批选择正确程序，Debug 的 setter 仍会检查当前程序 |
| 共享 Mesh | 为每个箱子创建并上传相同几何 | 逐物体写 model、绑定 VAO、提交 draw |

还有哪些工作可以省？本场景中 40 个箱子在创建后不再移动，可以缓存它们的模型矩阵，省掉每帧重复的三角函数和矩阵乘法。代价是 Transform 改变时必须同步更新缓存。若分析表明瓶颈是大量 draw 提交，则可研究实例化绘制，把每个实例的矩阵作为实例属性提供。这两项属于后续实验，当前主程序尚未实现。

评估收益时固定相机、随机种子、分辨率和构建类型。项目的 Window 默认调用 `glfwSwapInterval(1)`，垂直同步可能让两个版本显示相同 FPS。要区分 CPU 提交耗时和 GPU 绘制时间，可以分别用 CPU 计时和异步读取的 GPU 时间查询。不要在每个 draw 后读回像素，否则同步等待会改变测量对象。更多改动见 [渲染优化与资源管理](opengl_rendering_optimizations.md)。

## 8. 四个实验，先预测再运行

每次从原版示例开始，改完执行 `cmake --build out/lesson01 --config Debug`，然后用普通窗口观察。`--check` 的参考颜色只对应原版。建议每次写下预测、实测和原因。

### 实验 A · 只改一个偏移量

把颜色属性改为 `{1, 3, stride, sizeof(float)}`。新的属性仍在单个顶点范围内，因此 Mesh 的布局检查会通过。手算第一个顶点读取的三个 float，再看画面。

<details><summary>查看推导</summary>

从第二个 float 开始读，取到的是 `(y, r, g)`。左下顶点从红色变成 `(-0.5, 1, 0)`，写入普通归一化颜色缓冲时负通道会被限制到 0。位置属性没有变化，所以轮廓不动。布局合法不代表语义正确。
</details>

### 实验 B · 只改 CPU 数据

在循环内、`mesh.draw()` 之前加入 `object.rotationDegrees.z = 30.0f;`。观察一次，再在下一行补上 `program.setMat4("model", object.modelMatrix());`。

<details><summary>查看推导</summary>

第一次画面不动，因为 Program 仍保存初始化时写入的单位矩阵。第二次旋转 30°。固定旋转只需初始化时写一次。想让它持续旋转，可以将角度改成 `static_cast<float>(glfwGetTime()) * 45.0f`，表示每秒 45°。
</details>

### 实验 C · 用同一个 Mesh 画两次

用下面的代码替换循环内原来的 `mesh.draw();`。先预测结果，再删掉第二次 `setMat4` 看看。

```cpp
object.scale = glm::vec3(0.45f);
for (float x : {-0.5f, 0.5f}) {
    object.position.x = x;
    program.setMat4("model", object.modelMatrix());
    mesh.draw();
}
```

这里的“删掉第二次”可以通过给 setter 加上 `if (x < 0.0f)` 来实现。

<details><summary>查看推导</summary>

原版左右各一个三角形。只更新左边的矩阵时，两次绘制重叠在左边。程序依然提交两次 draw。这个实验可以直接解释主项目为什么共享一份材质却仍要写 40 次 model。
</details>

### 实验 D · 开启背面剔除

在循环之前加入 `glEnable(GL_CULL_FACE);`，保持默认正面约定和背面剔除模式。先运行，再交换第二、第三个顶点的整行数据。

<details><summary>查看推导</summary>

原顺序在屏幕上逆时针，交换后变成顺时针，三角形被剔除。若恢复原顺序，再让 `object.scale.x = -1.0f` 并上传矩阵，镜像也会反转绕序。这个例子没有法线属性，仍然能判定正反面。
</details>

## 9. 合上源码后的复习卡

| 问题 | 一句话核对 |
|---|---|
| GLFW 初始化成功后能立刻创建 Mesh 吗？ | 还需创建并激活上下文，并通过 GLAD 加载入口。 |
| 为什么不能复制 Buffer，却能复制 Transform？ | 前者拥有需释放的 GL 名字，后者仅包含独立的数值。 |
| 改绑另一个 VBO 会改变已记录的属性来源吗？ | 单独改绑不会，重新指定属性指针才会改变此处记录的来源。 |
| 第三个顶点的蓝色分量偏移是多少？ | `2 × 20 + 8 + 2 × 4 = 56` 字节。 |
| 为什么 `mesh.draw()` 看不到 model 参数？ | 顶点着色器读取当前程序里保存的 uniform。 |
| 屏幕中心为什么没有得到等量 RGB？ | 屏幕中心与三角形重心不重合。 |
| 箱子都不动，缓存了矩阵还能省掉全部 model 上传吗？ | 当前逐物体共用一个 model 位置，仍要切换它的值。 |
| 怎样证明优化让 GPU 更快？ | 先隔离变量，再测 GPU 时间，API 调用次数只说明提交路径变化。 |

**本课的过关练习**：不用复制顶点数组，画出两个大小不同、方向相反的旋转三角形。限制为一个 Window、一个 Program、一个 Mesh，循环内两次矩阵写入和两次 draw。完成后解释为什么两次 draw 之间既不需要再次 `use()`，也不需要上传顶点。能讲清这一点，再读 [贴图封装](../include/gl_texture.hpp) 和 [光照封装](../include/gl_lighting.hpp) 时，就可以继续追问纹理单元、采样器和光源参数分别属于谁。
