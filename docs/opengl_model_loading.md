# CG_Lab 使用与原理 02 · 从模型文件到一次绘制

**技术报告与动手实验**　｜　C++20 · OpenGL 3.3 Core · Assimp 6.0.6 · MSVC x64

一个风车有四片叶片，应该创建几个 `Mesh`？只看画面，很难回答。导出文件可以把四片叶片合并，也可以只存一片，让四个节点引用它。读完这份报告，你可以从文件和调试器里分别数出**几份几何、几个实例、几次绘制**。

![ModelDemo 默认视角的实际帧缓冲截图。旗帜和门廊共用棋盘贴图，叶片、塔身与树木使用纯色材质。](windmill.png)

*图 1　项目自带风车的实机渲染。15 份几何，15 个实例，2,744 个三角形。按住空格可以观察三角形的边。*

## 1　先动手，用三个模型回答三个问题

在仓库根目录打开 PowerShell。已有构建缓存时可以直接从第二行开始。

```powershell
cmake --preset windows-msvc
cmake --build --preset windows-msvc-debug
$demo = ".\out\build\windows-msvc\Debug\ModelDemo.exe"
& $demo .\model\quad.obj
& $demo .\model\instances.gltf
& $demo
```

每个窗口按 Esc 退出后再看下一个。A / D 水平旋转，W / S 调整俯仰，主键盘 + / − 拉近或拉远，R 恢复视角，按住空格显示线框。原有多光源实验仍由 `CG_Lab.exe` 启动。

| 打开文件 | 观察什么 | 适合下断点的地方 |
|---|---|---|
| [quad.obj](../model/quad.obj) | 一行四边形如何变成两个三角形 | [uploadMesh](../src/gl_model_loader.cpp#L37) 的返回语句 |
| [instances.gltf](../model/instances.gltf) | 一份顶点数据如何画在两个位置 | [visit](../src/gl_model_loader.cpp#L169) 的 `instances_.push_back` |
| [windmill.obj](../model/windmill/windmill.obj) | 旗帜和门廊为什么能共用贴图 | [TextureCache::resolve](../src/gl_model_loader.cpp#L114) 的缓存查询 |

运行 `& $demo --snapshot` 可在当前工作目录输出 `model.ppm`。同名文件会被覆盖。也可以在参数后加模型路径。这个模式创建隐藏窗口，仍然需要可用的 OpenGL 上下文。

> **构建环境**　预设使用 VS 2022 和 `C:/dev/vcpkg`。本机旧版 vcpkg 中的 kubazip 0.3.15 下载校验曾失败，当前构建缓存指定了官方 0.3.16 的本地 overlay。删除整个 `out` 会同时删除该配方。全新配置时请使用含 [kubazip 0.3.16 的 vcpkg 版本](https://github.com/microsoft/vcpkg/commit/bf8c3105149b710563c4aaadd33716386ca6213d) 或更新版本，保留下载校验。

## 2　从已有的 Mesh 开始

[LearnOpenGL 的 Mesh 章节](https://learnopengl.com/Model-Loading/Mesh) 把上传缓冲、配置顶点属性和绑定贴图放在一个类里。[Model 章节](https://learnopengl.com/Model-Loading/Model) 再把文件中的多个网格组织起来。项目里已经有管理 GPU 资源的类，我们保留了这些类的边界。

| 教程里的操作 | 本项目的实现 | 谁负责释放 |
|---|---|---|
| `setupMesh()` | [Mesh 的索引构造函数](../include/gl_mesh.hpp#L50) 创建并配置 VAO、VBO、EBO | Mesh 的 RAII 成员 |
| 从文件取出顶点和索引 | [ModelLoader](../src/gl_model_loader.cpp#L153) 生成两个临时数组 | 上传完成后局部变量析构 |
| 记录一份几何所用的材质 | [SubMesh](../include/gl_model.hpp) 持有 Mesh 和材质下标 | Model 的网格表 |
| 读取贴图、避免重复上传 | TextureCache 查找纹理表下标 | Model 的纹理表 |
| `Draw(shader)` | [Model::draw](../include/gl_model.hpp#L37) 设置矩阵和材质，再调用 `Mesh::draw()` | 调用方持有 Program |

下图按实际访问方向画出了四张表。沿箭头走一次，就能读懂绘制循环。

```text
instances_[i]   { meshIndex, nodeToModel }
                      │
                      ▼
meshes_[j]      { geometry, materialIndex } ── geometry.draw() → glDrawElements
                                  │
                                  ▼
materials_[k]   { diffuseIndex, specularIndex, settings }
                       │              │            └─ 单元号 0、1 和 shininess
                       ▼              ▼
textures_[]       Texture2D       Texture2D
```

**为什么用下标？** `std::vector` 扩容时可能搬移元素。加载过程中一直在追加纹理，指向旧元素的指针可能失效。只要不删除和重排元素，原来的下标仍指向同一项。加载完成后，Model 只提供只读访问器。

## 3　实验一 · 追踪一个四边形

打开 [quad.obj](../model/quad.obj)。最后一行是 `f 1/1 2/2 3/3 4/4`，斜杠前后分别为位置编号和 UV 编号。OBJ 在这里从 1 编号。Assimp 输出的 `aiFace::mIndices` 已经可以直接索引顶点数组，再减 1 会造成越界。

```text
4 (0,1) ┌─────────────┐ 3 (1,1)      位置从 (-1,-1) 到 (1,1)
        │           ╱ │
        │        ╱    │              对角线仅示意
        │     ╱       │              两个三角形可以共享两个顶点
1 (0,0) └─────────────┘ 2 (1,0)
```

### 3.1　导入阶段做了哪些事

在 [ReadFile 调用](../src/gl_model_loader.cpp#L153) 旁观察这些选项。它们的含义可对照 [Assimp 6.0.6 的后处理定义](https://github.com/assimp/assimp/blob/v6.0.6/include/assimp/postprocess.h)。

| 选项 | 在这节实验中的作用 |
|---|---|
| `Triangulate` | 把四边形拆成两个三角形 |
| `SortByPType` | 按图元类型分组。加载器只上传三角形，跳过独立的点和线 |
| `GenNormals` | 文件缺少法线时生成面法线。折角可能需要拆分顶点 |
| `JoinIdenticalVertices` | 合并属性一致的顶点。位置相同但 UV 或法线不同的点仍需分开 |
| `FlipUVs` | 变换 V 坐标，解码图片时保持原始行顺序 |
| `ValidateDataStructure` | 请 Assimp 检查导入后的数据结构。上传前还会检查面长和索引范围 |

在 `uploadMesh` 返回前查看 `vertices.size()` 和 `indices.size()`。这个样例的实测值是 **4 和 6**。前者回答“存了几个顶点”，后者回答“GPU 需要取几次顶点索引”。

### 3.2　从分开的数组到一条顶点记录

Assimp 为位置、法线和 UV 分配独立的数组。循环每次取相同下标 `i`，把三组属性装进一个 [Vertex](../include/gl_vertex.hpp)。没有 UV 时填入 `(0,0)`。当前默认 GLM 布局如下。

| location | C++ 字段 | GLSL 输入 | 字节偏移 | 字节数 |
|---|---|---|---:|---:|
| 0 | position | aPos | 0 | 12 |
| 1 | normal | aNormal | 12 | 12 |
| 2 | texCoords | aTexCoords | 24 | 8 |

按这个布局，VBO 接收 `4 × 32 = 128` 字节，EBO 接收 `6 × 4 = 24` 字节。两个三角形的绘制参数为 `glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr)`。**上传时传字节数，绘制时传索引个数。** 若把 24 传给绘制调用，GPU 会尝试读取过多的索引。

源码始终使用 `sizeof(Vertex)` 和 `offsetof(Vertex, texCoords)`。将来打开 GLM 对齐选项后，编译器可能在成员之间插入填充字节。用这两个表达式可以让 VAO 遵循真实的内存布局。[顶点着色器](../shader/0.test_min/1.cast_spot_light.vs) 的三个槽位与之对应。

### 3.3　为什么函数返回后还能画

[Buffer::upload](../include/gl_buffer.hpp#L44) 在构造阶段调用 `glBufferData`，数据已经交给 OpenGL。两个临时数组随函数结束释放。[Importer](https://github.com/assimp/assimp/blob/v6.0.6/include/assimp/Importer.hpp) 管理读取出的场景，因此 Model 不保存 `aiMesh*` 或 `aiScene*`。离开 `load` 时，模型所需的 GPU 对象、矩阵和下标都已有独立的存储。

这也解释了为什么要在窗口创建之后加载模型。创建和删除 GL 对象都依赖当前上下文。示例按 `GlfwContext → Window → Program → Model` 的顺序声明局部变量，退出时按相反顺序释放。

## 4　实验二 · 为什么一份 Mesh 能画两个三角形

在 [instances.gltf](../model/instances.gltf) 中，两个子节点的 `mesh` 都是 0。先不看代码，试着算出它们的局部原点经过父节点变换后落在哪里。

```text
父节点  平移 (0, 0.15, 0)，统一缩放 0.5
├── 左子节点  平移 (-1, 0, 0)，引用 mesh 0
└── 右子节点  平移 (+1, 0, 0)，引用 mesh 0
```

采用 GLM 列向量写法，右边的矩阵先作用。以右子节点的原点为例，依次执行以下运算。

| 步骤 | 结果 |
|---|---|
| 子节点向右平移 1 | (1, 0, 0) |
| 父节点统一缩小一半 | (0.5, 0, 0) |
| 父节点向上平移 0.15 | (0.5, 0.15, 0) |

左侧同理得到 `(-0.5, 0.15, 0)`。调试时展开 `instance.nodeToModel[3]` 就能看到平移列。若写成 `local * parent`，子节点的平移量会躲过父节点缩放，横坐标就成了 ±1。

[Assimp 的节点定义](https://github.com/assimp/assimp/blob/v6.0.6/include/assimp/scene.h) 将节点变换描述为相对于父节点的矩阵，节点保存的是场景网格表中的下标。代码中有两处细节容易混淆。

1. [toGlm](../src/gl_model_loader.cpp#L30) 将同一列的 `a1,b1,c1,d1` 依次送入 GLM。这样保留了矩阵的数学意义，平移量 `a4,b4,c4` 会进入第四列。
2. [visit](../src/gl_model_loader.cpp#L169) 计算 `parent * local`。第一次访问 mesh 0 时创建 GPU 资源，第二次命中 `meshIndices`。两次都会追加实例。没有网格的父节点也要递归，否则会丢失它的子节点。

| 样例 | 上传的 Mesh 数 | 实例数 | 每帧 glDrawElements 调用 |
|---|---:|---:|---:|
| 四边形 | 1 | 1 | 1 |
| 两个三角形 | 1 | 2 | 2 |
| 风车 | 15 | 15 | 15 |

这里节省了重复上传的开销。若想将重复实例合成一次绘制，还需提供实例矩阵属性并调用 `glDrawElementsInstanced`。当前实现保留逐次调用，便于观察 uniform 的变化。

### 从模型空间走到屏幕

完整的变换关系为

```text
clip = projection × view × world × nodeToModel × localPosition
                           └────────┬─────────┘
                             uniform model
```

[ModelDemo](../src/model_demo.cpp) 用变换后的顶点计算包围盒中心和半对角线长度，再通过 `world = S(1/radius) × T(-center)` 统一观察尺度。把模型放到原有场景时，可以直接给 `draw` 传自己的世界矩阵。顶点着色器用逆转置矩阵处理法线，以适应非均匀缩放。不要将任一缩放轴设为零，否则矩阵不可逆。

注意测试与演示的区别。测试给 `world`、`view`、`projection` 都传单位矩阵，所以可以直接用 ±0.5 预测像素。演示程序额外做了居中、相机旋转与透视投影。

## 5　实验三 · 跟踪一张贴图

打开 [windmill.mtl](../model/windmill/windmill.mtl)，搜索 `Awning` 和 `Banner`。两个材质都通过 `map_Kd` 引用 `../../texture/checker.ppm`，高光指数分别是 12 和 64。

1. `resolve` 以模型文件所在目录拼接贴图路径，并用 `lexically_normal()` 消去冗余的路径段。
2. 第一次读取时，[Texture2D::fromFile](../include/gl_texture.hpp) 解码和上传图片，缓存记录路径对应的纹理表下标。
3. 第二个材质查询同一路径，取得同一下标。材质各自保留高光指数。
4. 绘制时，`textures_[diffuseIndex].bind(0)` 把对象挂到单元 0。[setMaterial](../include/gl_lighting.hpp#L111) 让 `material.diffuse` 从单元 0 取样。镜面贴图同理使用单元 1。

**特别容易混淆的三个数**

| 数值 | 由谁决定 | 用在哪里 |
|---|---|---|
| `diffuseIndex` | C++ 纹理表的追加顺序 | 查找 Texture2D 对象 |
| `texture.handle()` | OpenGL 创建纹理时返回 | `glBindTexture` |
| `diffuseUnit` | CPU 和 shader 约定，本例为 0 | `glActiveTexture` 和 sampler uniform |

**为什么只有一张外部图片，却有 16 个纹理对象？** 13 种纯色漫反射、2 种纯色镜面反射，加上 1 张共用的棋盘图。纯色通过 1×1 RGBA 纹理表示，相同颜色只上传一次。这样所有部件都可以使用现有[片段着色器](../shader/0.test_min/1.cast_spot_light.fs)。代价是多创建了一些小纹理对象，大量材质场景可以改为颜色 uniform。

### 图片方向和失败处理

- OBJ 样例在导入时翻转 UV。外部图片设置 `flipVertically = false`，内嵌图片也不翻行。若再翻一次图像，渐变卡片上下颠倒。棋盘图有重复花纹，观察渐变更容易发现这个问题。
- 文件贴图请求 RGBA 输出，灰度图可得到相同的 R、G、B 值，紧密排列的一行也满足默认 4 字节对齐。原有调用保持默认通道数。
- 找不到图片会输出路径并使用材质颜色。没有可用的模型文件或没有三角形时，加载器抛出异常。演示程序在入口捕获异常，输出原因并以非零状态退出。
- 内嵌纹理由 [embeddedTexture](../src/gl_model_loader.cpp#L73) 处理。压缩块由 stb_image 从内存解码，未压缩数据逐像素取出 RGBA 分量。自动化样例重点覆盖外部文件和纯色回退。

## 6　接到自己的场景

在 [src/main.cpp](../src/main.cpp) 的多光源练习中可以这样尝试。保留现有视图、投影以及光源上传逻辑。以下是插入片段，完整独立入口见 [model_demo.cpp](../src/model_demo.cpp)。

```cpp
#include "gl_model_loader.hpp"

// 在窗口创建后、渲染循环之前做一次
const auto windmill = t::ModelLoader::load(MODEL_DIR "/windmill/windmill.obj");
const auto placement = glm::translate(glm::mat4(1), glm::vec3(0, 1.45f, 0));

// 每帧在画完箱子后、切换到灯泡程序前调用
lightingProgram.use();
windmill.draw(lightingProgram, placement);
t::setMaterial(lightingProgram, material); // 恢复原来箱子的高光指数等参数
```

这个模型底部在 `y = -0.45`，中央箱子顶面在 `y = 1`，所以向上移动 1.45 可以把底座放到箱子上。模型宽于箱子，适合作为位置校验。后续绘制地面和箱子时，继续按原程序绑定各自的贴图。Model 会改写 `model`、材质 uniform、纹理单元和 VAO，调用方负责设置下一批所需的状态。

## 7　验证、排错与练习

[ModelTests](../tests/model_tests.cpp) 使用隐藏的 GLFW 窗口，在真实 OpenGL 上下文中执行。测试检查的是导入后的结构和绘制结果，两者可以捕获不同类型的错误。

```powershell
ctest --test-dir out/build/windows-msvc -C Debug -V
cmake --build out/build/windows-msvc --config Release
ctest --test-dir out/build/windows-msvc -C Release --output-on-failure
```

本机使用 AMD Radeon Graphics、OpenGL 3.3 Core、MSVC 19.39。Debug 与 Release 均通过 `model_import_and_draw`。这是一项集成测试，包含下列检查。

| 检查对象 | 可复现的观测结果 |
|---|---|
| 文件不存在 | 捕获加载异常 |
| 两个实例 | 只上传一个 3 顶点网格。读回窗口宽度 1/4、1/2、3/4 处的中线像素，结果为亮、暗、亮 |
| 四边形 | 4 顶点、6 索引。漫反射图宽 4、镜面图宽 8。左上蓝色占优、左下红色占优 |
| 风车 | 15 种材质，两个材质共享唯一一张宽度超过 1 的外部纹理 |
| 资源释放 | 局部对象退出作用域后，`glGetError()` 返回 `GL_NO_ERROR` |

另做了一次缺图实验。在独立目录复制 `quad.obj` 和 `quad.mtl`，将 `Kd` 改为 `1 0 0`，让两张贴图指向不存在的文件。Release 版打印了两个缺失路径，仍然完成绘制，截图中心像素的 RGB 为 `(226, 0, 0)`。红通道低于 255 是因为材质色还要参与光照计算。复现时只需确认红色占优，具体数值会受光源与视角影响。

### 三个可以自己验证的预测

每次只改变一项。修改源文件或模型后重新构建，构建目标会把资源同步到可执行文件旁。做完实验恢复原值。

1. **矩阵顺序**　把 `parent * toGlm(...)` 两边交换。先猜右侧三角形的中心，再在调试器里看矩阵的第四列。预期横坐标从 0.5 变为 1，节点测试失败。
2. **纹理复用**　只把 Banner 的图片改成 `../../texture/gradient.ppm`。预期旗帜变为渐变色，门廊仍是棋盘图，纹理数从 16 增加到 17。原先验证共享的测试会按预期失败。
3. **索引与线框**　打开四边形，按住空格。能看见一条对角线。再观察风车窗框的折角，相同位置可能因为法线不同而持有多条顶点记录。

### 实现边界

这版面向静态三角形模型，读取第一套 UV、第一张漫反射和镜面贴图，有贴图时优先用贴图，未叠乘材质色。外部贴图按模型目录解析，建议 OBJ 与 MTL 放在同一目录。缓存只在单次加载中共享。节点变换已展开，未保留可编辑的动画层级。没有实现骨骼蒙皮、透明排序、法线贴图或完整 glTF 金属度与粗糙度材质。能读入某个格式的几何，不代表能复现原软件中的全部材质效果。

如果继续扩展，建议先尝试法线可视化。把片段输出临时换为 `vec4(normalize(Normal) * 0.5 + 0.5, 1.0)`，用颜色观察面方向。这样可以单独检查法线生成与变换，再回到多光源计算。
