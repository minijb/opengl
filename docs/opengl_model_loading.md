# CG_Lab 使用与原理 02 · 从模型文件到一次绘制

**技术报告与动手实验**　｜　C++20 · OpenGL 3.3 Core · Assimp 6.0.6 · MSVC x64

一个风车有四片叶片，应该创建几个 `Mesh`？只看画面，很难回答。导出文件可以把四片叶片合并，也可以只存一片，让四个节点引用它。读完这份报告，你可以从文件和调试器里分别数出**几份几何、几个实例、几次绘制**。

![ModelDemo 默认视角的实际帧缓冲截图。旗帜和门廊共用棋盘贴图，叶片、塔身与树木使用纯色材质。](windmill.png)

*图 1　项目自带风车的实机渲染。15 份几何，15 个实例，2,744 个三角形。按住空格可以观察三角形的边。*

**阅读建议**　第一次学习请按第 1–7 节走完三个模型。已有基础可以直接看[与 LearnOpenGL 的源码对照](#comparison)、[贴图调色实验](#tint)和[加载方案选型](#choices)。现阶段建议保留 Assimp，先用一组可复现的实验补齐材质处理。

想读懂 `Model::draw()`，可以从[第 2.1 节的子网格与材质](#submesh)开始。想知道 `model.min_` 和 `model.max_` 有什么用，可以跟着[第 4.1 节的包围盒实验](#aabb)算出模型的中心和缩放比例。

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

每个窗口按 Esc 退出后再看下一个。A / D 水平旋转，W / S 调整俯仰，主键盘 + / − 拉近或拉远，R 恢复视角，按住空格显示线框。原有的[多光源箱子实验](../place/main_6.multiple_lights.cpp)已存档。

运行 `.\out\build\windows-msvc\Debug\CG_Lab.exe` 进入[风车岛场景](../src/main.cpp)。WASD 移动，鼠标转向，滚轮缩放，R 恢复视角，Esc 退出。按 1、2、3 分别开关平行光、提灯点光源和照向塔身的聚光灯。加上 `--snapshot` 可在当前目录保存首帧 `windmill.ppm`，同名文件会被覆盖。

| 打开文件 | 观察什么 | 适合下断点的地方 |
|---|---|---|
| [quad.obj](../model/quad.obj) | 一行四边形如何变成两个三角形 | [uploadMesh](../src/gl_model_loader.cpp#L38) 的返回语句 |
| [instances.gltf](../model/instances.gltf) | 一份顶点数据如何画在两个位置 | [visit](../src/gl_model_loader.cpp#L171) 的 `instances_.push_back` |
| [windmill.obj](../model/windmill/windmill.obj) | 旗帜和门廊为什么能共用贴图 | [TextureCache::resolve](../src/gl_model_loader.cpp#L115) 的缓存查询 |

运行 `& $demo --snapshot` 可在当前工作目录输出 `model.ppm`。同名文件会被覆盖。也可以在参数后加模型路径。这个模式创建隐藏窗口，仍然需要可用的 OpenGL 上下文。

> **构建环境**　预设使用 VS 2022 和 `C:/dev/vcpkg`。本机旧版 vcpkg 中的 kubazip 0.3.15 下载校验曾失败，当前构建缓存指定了官方 0.3.16 的本地 overlay。删除整个 `out` 会同时删除该配方。全新配置时请使用含 [kubazip 0.3.16 的 vcpkg 版本](https://github.com/microsoft/vcpkg/commit/bf8c3105149b710563c4aaadd33716386ca6213d) 或更新版本，保留下载校验。

## 2　从已有的 Mesh 开始

[LearnOpenGL 的 Mesh 章节](https://learnopengl.com/Model-Loading/Mesh) 把上传缓冲、配置顶点属性和绑定贴图放在一个类里。[Model 章节](https://learnopengl.com/Model-Loading/Model) 再把文件中的多个网格组织起来。项目里已经有管理 GPU 资源的类，我们保留了这些类的边界。

| 教程里的操作 | 本项目的实现 | 谁负责释放 |
|---|---|---|
| `setupMesh()` | [Mesh 的索引构造函数](../include/gl_mesh.hpp#L50) 创建并配置 VAO、VBO、EBO | Mesh 的 RAII 成员 |
| 从文件取出顶点和索引 | [ModelLoader](../src/gl_model_loader.cpp#L155) 生成两个临时数组 | 上传完成后局部变量析构 |
| 记录一份几何所用的材质 | [SubMesh](../include/gl_model.hpp) 持有 Mesh 和材质下标 | Model 的网格表 |
| 读取贴图、避免重复上传 | TextureCache 查找纹理表下标 | Model 的纹理表 |
| `Draw(shader)` | [Model::draw](../include/gl_model.hpp#L37) 设置矩阵和材质，再调用 `Mesh::draw()` | 调用方持有 Program |

<a id="submesh"></a>

### 2.1　SubMesh 和 ModelMaterial 各管什么

看图 1 的风车。门廊和旗帜形状不同，用的却是同一张棋盘图。假如我们希望旗帜上的高光更集中，应该改顶点、改图片，还是改材质？先看 [gl_model.hpp 中的定义](../include/gl_model.hpp#L12)。

```cpp
struct ModelMaterial {
    std::size_t diffuseIndex;
    std::size_t specularIndex;
    float shininess = 32.0f;
};

struct SubMesh {
    Mesh geometry;
    std::size_t materialIndex;
};

struct MeshInstance {
    std::size_t meshIndex;
    glm::mat4 nodeToModel;
};
```

| 要回答的问题 | 对应类型 | 在代码里看什么 |
|---|---|---|
| 画什么形状？ | [Mesh](../include/gl_mesh.hpp#L31) | 持有 VAO、VBO 和可选的 EBO，记录顶点数或索引数 |
| 这份几何用哪种材质？ | `SubMesh` | `geometry` 按值持有一个 Mesh，`materialIndex` 指向材质表中的一项 |
| 表面用什么贴图，高光有多集中？ | `ModelMaterial` | 两个纹理下标选择图片，`shininess` 保存高光指数 |
| 这份几何在模型里摆在哪里？ | `MeshInstance` | `meshIndex` 选择子网格，`nodeToModel` 把它从节点局部空间变换到模型空间 |

开头问题的答案是修改旗帜材质的 `shininess`。在当前光照公式下，高光指数越大，高光越集中。打开 [windmill.mtl](../model/windmill/windmill.mtl)，可以看到门廊 `Awning` 的 `Ns` 是 12，旗帜 `Banner` 的 `Ns` 是 64。两者的 `map_Kd` 指向同一张图，仍然可以有不同的高光表现。

### 2.2　沿着四张表追踪一次绘制

[Model 的四个 vector](../include/gl_model.hpp#L66) 分别保存实例、子网格、材质和纹理。下面按绘制时的访问顺序排列。箭头表示用上一级记录的下标查找下一级对象。

```text
instances_[i]   { meshIndex, nodeToModel }
                      │
                      ▼
meshes_[j]      { geometry, materialIndex } ── geometry.draw() → glDrawElements
                                  │
                                  ▼
materials_[k]   { diffuseIndex, specularIndex, shininess }
                       │              │            └─ 高光指数
                       ▼              ▼
textures_[]       Texture2D       Texture2D
```

**为什么用下标？** `std::vector` 扩容时可能搬移元素。加载过程中一直在追加纹理，指向旧元素的指针可能失效。只要不删除和重排元素，原来的下标仍指向同一项。加载完成后，Model 只提供只读访问器。

现在对照 [Model::draw()](../include/gl_model.hpp#L37)。调用方已经用 `program.use()` 选好着色器，并设置了相机和光源。所有实例都用单元 0 采样漫反射贴图，用单元 1 采样镜面贴图。每次调用 `draw()` 时，在循环前设置一次这两个采样器即可。

```cpp
constexpr int diffuseUnit = 0;
constexpr int specularUnit = 1;
program.setInt("material.diffuse", diffuseUnit);
program.setInt("material.specular", specularUnit);
```

进入实例循环后，材质决定这次要绑定哪两张纹理、使用多大的高光指数。

```cpp
// ① 从当前实例找到子网格，再从子网格找到材质
const auto& part = meshes_[instance.meshIndex];
const auto& material = materials_[part.materialIndex];

// ② 设置这一次绘制的模型矩阵和高光指数
program.setMat4("model", world * instance.nodeToModel);
program.setFloat("material.shininess", material.shininess);

// ③ 从纹理表取出两个对象，分别绑定到约定的纹理单元
textures_[material.diffuseIndex].bind(diffuseUnit);
textures_[material.specularIndex].bind(specularUnit);

// ④ 使用刚才设置好的矩阵、材质和纹理绘制几何
part.geometry.draw();
```

下面是本机用 Assimp 6.0.6 加载风车后读到的值。下标从 0 开始，具体编号取决于导入和遍历顺序。程序通过字段查表，无需写死编号。

| 绘制对象 | 实例下标 | `meshIndex` | `materialIndex` | `diffuseIndex` | `specularIndex` | `shininess` |
|---|---:|---:|---:|---:|---:|---:|
| 门廊 | 8 | 8 | 8 | 10 | 1 | 12 |
| 旗帜 | 14 | 14 | 14 | 10 | 1 | 64 |

以旗帜为例，`materials_[14]` 保存 `diffuseIndex = 10`，`Model::draw()` 统一指定 `diffuseUnit = 0`。把实际数值代入后，漫反射贴图的设置可以展开成两条语句。

```cpp
program.setInt("material.diffuse", 0);  // 着色器从纹理单元 0 取样
textures_[10].bind(0);                  // 把纹理表中下标为 10 的棋盘图挂到单元 0
```

**下标 10 回答“从哪里取”，单元号 0 回答“绑定到哪里”。** `program.setInt` 设置采样器的单元号，`Texture2D::bind` 把纹理绑定到该单元。两处都用同一个 `diffuseUnit`，才能让着色器找到选中的图片。第 5 节还会区分这两个数与 OpenGL 纹理对象的句柄。

### 2.3　为什么 SubMesh 只保存材质下标

如果把整个 `ModelMaterial` 按值放进每个 `SubMesh`，四个轮胎就会各自保存一份材质参数。它们仍然可以通过纹理下标共享图片，但要统一修改高光指数，就得维护四份参数。单独建立材质表后，多个子网格可以引用同一份设置。

以一辆假想的汽车为例。先假设四个轮胎的几何各不相同，但都使用同一种橡胶材质。

```text
meshes_[0]  车身 ─────────────────→ materials_[0]  车漆
meshes_[1]  车窗 ─────────────────→ materials_[1]  玻璃
meshes_[2]  左前轮 ──┐
meshes_[3]  右前轮 ──┤
meshes_[4]  左后轮 ──┼────────────→ materials_[2]  橡胶
meshes_[5]  右后轮 ──┘
```

再改变一个条件。假如四个轮胎连几何也相同，且文件中的四个节点都引用同一个网格，就只需要一个轮胎 `SubMesh` 和四个不同的 `MeshInstance`。这与第 4 节的双三角形使用同一种机制。

| 复用哪一层 | 判断依据 | 例子 |
|---|---|---|
| 共享几何及其材质 | 多个实例的 `meshIndex` 相同 | [双三角形](../model/instances.gltf) 的两个实例都引用 `meshes_[0]`，矩阵不同 |
| 共享材质 | 多个子网格的 `materialIndex` 相同 | 汽车示意图中的四个不同轮胎网格 |
| 共享图片 | 多个材质的纹理下标相同 | 风车门廊和旗帜的 `diffuseIndex` 都是 10，高光指数不同 |

**设计边界**　当前 `materialIndex` 属于 `SubMesh`。因此，引用同一子网格的多个实例默认使用同一材质。如果要让同一份轮胎几何分别呈现新旧两种橡胶效果，可以将来给实例增加可选的材质下标，在绘制时优先使用它。当前接口只提供只读访问器，尚未实现这种覆盖。

### 2.4　这些下标从哪里来

在[加载器的节点遍历代码](../src/gl_model_loader.cpp#L171) 中，可以看到两次 `try_emplace`。它们把 Assimp 场景里的编号映射到本项目的数组下标。

| Assimp 提供的数据 | 加载器做了什么 | Model 中的结果 |
|---|---|---|
| `aiNode::mMeshes[i]` | 用场景网格编号查 `meshIndices`，首次遇到时上传几何 | `MeshInstance::meshIndex` 指向 `meshes_` |
| `aiMesh::mMaterialIndex` | 用场景材质编号查 `materialIndices`，首次遇到时读取材质 | `SubMesh::materialIndex` 指向 `materials_` |
| `aiMaterial` 的贴图和高光属性 | [TextureCache::read](../src/gl_model_loader.cpp#L140) 解析外部贴图、内嵌图或纯色，保存高光指数 | `ModelMaterial` 记录两个纹理下标及 `shininess` |
| `aiNode::mTransformation` | 累乘父节点与当前节点的矩阵，每遇到一次网格引用就追加一个实例 | `MeshInstance::nodeToModel` 保存这次摆放的变换 |

例如，若第一个读到的网格引用 Assimp 材质 7，而本地材质表还是空的，第一次插入会记录 `7 → 0`。此时子网格应保存 `entry->second`，即 0。另一个网格再次引用材质 7 时，`firstMaterial` 为假，继续复用下标 0。**风车样例中几列下标碰巧相等，代码仍需逐层查表。**

**断点练习**　在 [设置模型矩阵的这一行](../include/gl_model.hpp#L47) 暂停，此时 `part` 和 `material` 都已取得。加载风车，观察 `material.diffuseIndex == 10` 的两次绘制，比较 `part.materialIndex` 和 `material.shininess`。再打开双三角形，观察连续两次绘制的 `instance.meshIndex` 与 `instance.nodeToModel[3]`。前一个样例共享图片，后一个样例连几何也共享。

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

在 [ReadFile 调用](../src/gl_model_loader.cpp#L158) 旁观察这些选项。它们的含义可对照 [Assimp 6.0.6 的后处理定义](https://github.com/assimp/assimp/blob/v6.0.6/include/assimp/postprocess.h)。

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
2. [visit](../src/gl_model_loader.cpp#L171) 计算 `parent * local`。第一次访问 mesh 0 时创建 GPU 资源，第二次命中 `meshIndices`。两次都会追加实例。没有网格的父节点也要递归，否则会丢失它的子节点。

| 样例 | 上传的 Mesh 数 | 实例数 | 每帧 glDrawElements 调用 |
|---|---:|---:|---:|
| 四边形 | 1 | 1 | 1 |
| 两个三角形 | 1 | 2 | 2 |
| 风车 | 15 | 15 | 15 |

这里节省了重复上传的开销。若想将重复实例合成一次绘制，还需提供实例矩阵属性并调用 `glDrawElementsInstanced`。当前实现保留逐次调用，便于观察 uniform 的变化。

<a id="aabb"></a>

### 4.1　用 min_ 和 max_ 量出模型的大小

两个三角形的局部原点相距 1。现在要把它们一起放到屏幕中央，模型到底有多宽？只看两个原点会漏掉向外伸出的顶点。我们需要找到**所有实例中最靠左和最靠右的顶点**，再对 Y、Z 轴做同样的事。

[Model](../include/gl_model.hpp#L70) 用两个 `glm::vec3` 保存这六个数。它们确定了模型空间中的**轴对齐包围盒**（Axis-Aligned Bounding Box，AABB）。盒子的边与模型空间的 X、Y、Z 轴平行。

| 成员 | X 分量 | Y 分量 | Z 分量 |
|---|---|---|---|
| `min_` | 最小 x | 最小 y | 最小 z |
| `max_` | 最大 x | 最大 y | 最大 z |
| `max_ - min_` | 宽度 | 高度 | 深度 |

双三角形的所有顶点都在 `z = 0` 平面上，所以可以从正面把包围盒画成矩形。图中的实心点是三角形顶点，虚线表示边界。

```text
 y
 0.45   ┌······●···················●······┐ max_
        ·     / \                 / \     ·
        ·    /   \               /   \    ·
 0.15   ·   /     \      +      /     \   ·  + 为包围盒中心
        ·  /       \           /       \  ·
        · /         \         /         \ ·
-0.15   ●─────────────●·····●─────────────●
       min_                                → x
      -0.85         -0.15  0.15         0.85
```

右上角 `max_ = (0.85, 0.45, 0)` 在三角形外面。最右侧的点贡献了 x，顶端的点贡献了 y。**包围盒的角可以由不同顶点的坐标组合而成。**

### 4.2　为什么最小值一开始反而最大

看[遍历前的初始化](../src/gl_model_loader.cpp#L167)。

```cpp
model.min_ = glm::vec3((std::numeric_limits<float>::max)());
model.max_ = -model.min_;
```

先只考虑 X 轴。假设读到的三个 x 坐标依次为 `2, 5, 3`。如果最小值从 0 开始，每次取较小者都会留下 0，算出的宽度是 5，实际宽度只有 `5 - 2 = 3`。如果所有 x 都是负数，从 0 开始更新最大值也会犯同样的错误。

所以先把 `min_` 的三个分量都设为最大的有限 float，约为 `3.4 × 10³⁸`，把 `max_` 设为它的相反数。第一个坐标有限的顶点会同时成为当前的最小值和最大值。注意 `std::numeric_limits<float>::min()` 返回最小的正规格化正浮点数，约为 `1.18 × 10⁻³⁸`。要直接取得最负的有限值可以用 `lowest()`。

接着看[每个实例的顶点循环](../src/gl_model_loader.cpp#L188)。

```cpp
const auto& v = mesh.mVertices[j];
const glm::vec3 p{transform * glm::vec4(v.x, v.y, v.z, 1.0f)};
model.min_ = glm::min(model.min_, p);
model.max_ = glm::max(model.max_, p);
```

这里有两个值得下断点的地方。

1. **先统一坐标系。** `transform` 是从当前节点累乘到模型空间的矩阵。齐次坐标的最后一项为 1，平移会作用到这个点。若直接比较原始顶点，两个实例都会落在同一组局部坐标上。
2. **再逐分量比较。** `glm::min` 分别选取两个向量中较小的 x、y、z，`glm::max` 同理。循环放在 `if (firstMesh)` 外面，因为同一份几何只上传一次，每个摆放位置都要参与边界计算。

### 4.3　跟着两个实例手算一遍

[instances.gltf](../model/instances.gltf) 的局部顶点是 `(-0.7, -0.6, 0)`、`(0.7, -0.6, 0)` 和 `(0, 0.6, 0)`。仍按第 4 节开头的顺序，先平移子节点，再执行父节点的缩放和平移。

```text
左侧最小 x = (-0.7 - 1) × 0.5        = -0.85
右侧最大 x = ( 0.7 + 1) × 0.5        =  0.85
两侧最小 y = -0.6 × 0.5 + 0.15       = -0.15
两侧最大 y =  0.6 × 0.5 + 0.15       =  0.45
```

按文件中的左右顺序遍历，调试器里应该看到以下累计结果。小数经过了四舍五入。

| 已处理的实例 | `model.min_` | `model.max_` | 当前宽度 |
|---|---|---|---:|
| 仅左侧 | (-0.85, -0.15, 0) | (-0.15, 0.45, 0) | 0.70 |
| 左右两侧 | (-0.85, -0.15, 0) | (0.85, 0.45, 0) | 1.70 |

现在可以回答开头的问题了。两个原点相距 1，左右各多出 0.35，模型总宽度为 **1.70**。如果漏乘 `transform`，读到的宽度会是原始三角形的 1.40。若只统计首次上传的实例，宽度则会是 0.70。

### 4.4　用包围盒居中和缩放

[Model::center() 与 radius()](../include/gl_model.hpp#L59) 从这两个角算出盒子的中心与空间对角线的一半。

```cpp
glm::vec3 center() const { return (min_ + max_) * 0.5f; }
float radius() const { return glm::length(max_ - min_) * 0.5f; }
```

双三角形的尺寸为 `(1.70, 0.60, 0)`，中心为 `(0, 0.15, 0)`，半径为 `√(1.70² + 0.60²) / 2 ≈ 0.9014`。虽然深度为 0，宽和高仍然给出了有效半径。

**为什么取半条对角线？** 从盒子中心到八个角的距离相同，盒子内所有点都不会更远。因此以这个距离为半径的球能包住整个模型。对形状不规则的模型，这个球可能偏大。盒子中心也可能落在空隙中，就像图里两个三角形之间的加号。

[ModelDemo](../src/model_demo.cpp#L64) 用这个结果构造世界矩阵。

```cpp
const auto world = glm::scale(glm::mat4(1), glm::vec3(1 / model.radius())) *
                   glm::translate(glm::mat4(1), -model.center());
```

矩阵从右向左作用。先把包围盒中心移到原点，再沿三个轴统一缩放，让包围球半径变成 1。变换后的位置可以直接写成 `(p - center) / radius`。加载器在返回前会拒绝空模型、非有限半径和零半径，避免后续除以零。

| 模型 | 包围盒中心 | 半径约值 | 统一缩放倍数约值 |
|---|---|---:|---:|
| [双三角形](../model/instances.gltf) | (0, 0.15, 0) | 0.9014 | 1.1094 |
| [风车](../model/windmill/windmill.obj) | (0, 1.84685, 0) | 3.7919 | 0.2637 |

**动手验证**　在 [ModelLoader::load 返回前](../src/gl_model_loader.cpp#L200) 观察 `model.min_` 与 `model.max_`，再在构造 `world` 的位置查看中心和半径。风车的最低点为 −0.45，最高点为 4.1437，两者平均值正好是 1.84685。试着只保留缩放，预测风车会向屏幕哪一侧偏移，再运行验证。完成后恢复原来的矩阵。

### 4.5　从模型空间走到屏幕

完整的变换关系为

```text
clip = projection × view × world × nodeToModel × localPosition
                           └────────┬─────────┘
                             uniform model
```

第 4.4 节改变的是 `world`，相机的 `view` 和 `projection` 仍由演示程序单独设置。统一观察尺度有助于切换模型，画面能否完整容纳模型还取决于相机距离、视场角和窗口宽高比。把模型放到原有场景时，可以直接给 `draw` 传自己的世界矩阵。顶点着色器用逆转置矩阵处理法线，以适应非均匀缩放。不要将任一缩放轴设为零，否则矩阵不可逆。

只有在 `world`、`view`、`projection` 都是单位矩阵时，才能直接用模型空间的 ±0.5 预测这两个原点的屏幕位置。演示程序还会做居中、相机旋转与透视投影。

**以后还能用在哪里？** 视锥体剔除可以先检查整个盒子是否位于视野外。碰撞检测和鼠标拾取可以用盒子排除明显不相交的物体，再检查三角形。包围球的投影大小也能帮助选择细节层次（LOD）。

使用这些算法时要把参与比较的量放在同一坐标系。这里的 `min_` 和 `max_` 已包含节点变换，尚未包含 `world`。如果模型在世界中旋转，只变换这两个对角点可能漏掉其他方向的极值。一个简单做法是把模型空间包围盒的八个角都乘以 `world`，再逐分量求最小值和最大值，得到能覆盖模型的世界空间 AABB。

## 5　实验三 · 跟踪一张贴图

打开 [windmill.mtl](../model/windmill/windmill.mtl)，搜索 `Awning` 和 `Banner`。两个材质都通过 `map_Kd` 引用 `../../texture/checker.ppm`，高光指数分别是 12 和 64。

1. `resolve` 以模型文件所在目录拼接贴图路径，并用 `lexically_normal()` 消去冗余的路径段。
2. 第一次读取时，[Texture2D::fromFile](../include/gl_texture.hpp) 解码和上传图片，缓存记录路径对应的纹理表下标。
3. 第二个材质查询同一路径，取得同一下标。材质各自保留高光指数。
4. [Model::draw](../include/gl_model.hpp#L37) 让 `material.diffuse` 从单元 0 取样。轮到门廊或旗帜时，`textures_[material.diffuseIndex].bind(0)` 把棋盘图挂到单元 0。镜面贴图同理使用单元 1。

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
- 内嵌纹理由 [embeddedTexture](../src/gl_model_loader.cpp#L74) 处理。压缩块由 stb_image 从内存解码，未压缩数据逐像素取出 RGBA 分量。自动化样例重点覆盖外部文件和纯色回退。

## 6　接到自己的场景

在[存档的多光源练习](../place/main_6.multiple_lights.cpp)中可以这样尝试。保留现有视图、投影以及光源上传逻辑。以下是插入片段，完整独立入口见 [model_demo.cpp](../src/model_demo.cpp)。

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

按第 1 节构建 `ModelDemo` 后，可以在仓库根目录运行下面的命令。每次按 Esc 关闭窗口，再对照终端中的资源计数。需要查看顶点数和材质参数时，在 [Model::draw](../include/gl_model.hpp#L47) 设置断点。

```powershell
$demo = ".\out\build\windows-msvc\Debug\ModelDemo.exe"
& $demo .\model\instances.gltf
& $demo .\model\quad.obj
& $demo
```

| 检查对象 | 可复现的观测结果 |
|---|---|
| 两个实例 | 1 份几何、2 个实例。画面中有两个分开的三角形 |
| 四边形 | 4 顶点、6 索引。漫反射图宽 4、镜面图宽 8。左上蓝色占优、左下红色占优 |
| 风车 | 15 种材质，门廊和旗帜共享唯一一张宽度超过 1 的外部纹理，各自保留高光指数 12 和 64 |

另做了一次缺图实验。在独立目录复制 `quad.obj` 和 `quad.mtl`，将 `Kd` 改为 `1 0 0`，让两张贴图指向不存在的文件。Release 版打印了两个缺失路径，仍然完成绘制，截图中心像素的 RGB 为 `(226, 0, 0)`。红通道低于 255 是因为材质色还要参与光照计算。复现时只需确认红色占优，具体数值会受光源与视角影响。

### 三个可以自己验证的预测

每次只改变一项。修改源文件或模型后重新构建，构建目标会把资源同步到可执行文件旁。做完实验恢复原值。

1. **矩阵顺序**　把 `parent * toGlm(...)` 两边交换。先猜右侧三角形的原点位置，再在调试器里看矩阵的第四列。预期横坐标从 0.5 变为 1。
2. **纹理复用**　只把 Banner 的图片改成 `../../texture/gradient.ppm`。预期旗帜变为渐变色，门廊仍是棋盘图，纹理数从 16 增加到 17。
3. **索引与线框**　打开四边形，按住空格。能看见一条对角线。再观察风车窗框的折角，相同位置可能因为法线不同而持有多条顶点记录。

### 实现边界

这版面向静态三角形模型，读取第一套 UV、第一张漫反射和镜面贴图，有贴图时优先用贴图，未叠乘材质色。外部贴图按模型目录解析，建议 OBJ 与 MTL 放在同一目录。缓存只在单次加载中共享。节点变换已展开，未保留可编辑的动画层级。没有实现骨骼蒙皮、透明排序、法线贴图或完整 glTF 金属度与粗糙度材质。能读入某个格式的几何，不代表能复现原软件中的全部材质效果。

<a id="comparison"></a>

## 8　对照 LearnOpenGL，怎样一步步建立这些优势

先确定比较范围。本节对照 LearnOpenGL 的 [Model Loading 教程](https://learnopengl.com/Model-Loading/Model)、官方仓库的 [model.h](https://github.com/JoeyDeVries/LearnOpenGL/blob/master/includes/learnopengl/model.h) 和 [mesh.h](https://github.com/JoeyDeVries/LearnOpenGL/blob/master/includes/learnopengl/mesh.h)，本地实现以提交 `206482a` 为准。结论限于这里的静态模型加载路径。后续章节还会单独讲实例化和其他渲染技术。

**先分清两边已经具备的能力。** 双方都使用 Assimp、递归访问节点、上传索引网格，也都会让多个网格复用已加载的贴图。教程的 `textures_loaded` 就是一份缓存。项目新增的关键能力是让**同一份几何在不同位置正确出现**。沿着模型的四张表，还可以查清每一份资源由谁持有。

### 8.1　改造顺序与验收方法

如果从教程的两个头文件重新做一遍，建议一次只改一项。每一步都保留前一步的可运行样例。

| 步骤 | 对照源码时要找的地方 | CG_Lab 的做法 | 怎样证明收益，或者看见代价 |
|---|---|---|---|
| ① 明确 GPU 对象的所有者 | 教程 Mesh 保存裸 VAO、VBO、EBO 名字及 CPU 数组 | [GLObject](../include/gl_object.hpp#L51) 禁止拷贝，移动转移句柄，析构释放。Mesh 按值持有三个对象 | [Model](../include/gl_model.hpp#L31) 禁止复制，允许无异常移动。若要在 CPU 继续编辑顶点，需另存数据 |
| ② 分开几何与材质 | 教程 `Mesh::Draw` 同时选择贴图、设置采样器、发出绘制 | [SubMesh](../include/gl_model.hpp#L18) 保存材质下标，[Model::draw](../include/gl_model.hpp#L37) 负责绑定，[Mesh::draw](../include/gl_mesh.hpp#L97) 专注几何 | 原多光源立方体走非索引路径，导入模型走索引路径，复用同一个 Mesh 类。材质仍需匹配当前着色器 |
| ③ 保留父子变换 | 教程 [processNode](https://github.com/JoeyDeVries/LearnOpenGL/blob/master/includes/learnopengl/model.h#L63-L78) 会递归，但没有把节点局部矩阵传给子节点 | [visit](../src/gl_model_loader.cpp#L171) 把父矩阵作为参数，保存 `parent * local` | 双三角形的平移列为 ±0.5。当前只保存最终矩阵，将来编辑父节点还需保留层级 |
| ④ 按网格编号复用几何 | 教程每遇到一次节点中的网格引用就调用一次 `processMesh` | 用 `meshIndices` 记录场景网格编号与本地网格下标的对应关系，每次引用都写入实例表 | 加载 [instances.gltf](../model/instances.gltf) 得到 1 份几何、2 个实例。绘制次数仍为 2 |
| ⑤ 让材质共享贴图，各自保留参数 | 教程 [loadMaterialTextures](https://github.com/JoeyDeVries/LearnOpenGL/blob/master/includes/learnopengl/model.h#L160-L191) 逐项比较文件路径 | [TextureCache](../src/gl_model_loader.cpp#L98) 用规范化路径查哈希表，纯色用 RGBA 值查表，材质独立保存高光指数 | 对比旗帜与门廊。两者共用一张图，但高光指数分别为 64 和 12。不同 `load` 调用之间仍会重复加载 |
| ⑥ 处理缺失和内嵌图片 | 教程示例主要演示外部图片路径 | 先查场景内嵌图，再解析磁盘路径。缺图时由材质色产生 1×1 纹理 | 第 7 节缺图实验仍能画出红色。内嵌图片已有解码路径，现有自动化样例尚未覆盖 |
| ⑦ 让不同尺寸的模型便于观察 | 教程示例为选定的模型设置位置和缩放 | [遍历实例顶点](../src/gl_model_loader.cpp#L188) 求模型空间包围盒，[演示程序](../src/model_demo.cpp#L64) 再居中和缩放 | 换模型时沿用同一套相机。大量重复实例仍会重复计算顶点边界，可改用局部包围盒的八个角换取更快但可能偏大的边界 |
| ⑧ 验证最终像素 | 教程通过示例画面展示效果 | [ModelDemo 的截图功能](../src/model_demo.cpp#L16) 用 `glReadPixels` 读回整帧并写入 PPM 文件 | 通过截图检查两个实例是否重合、贴图是否上下颠倒。运行需要图形上下文 |

### 8.2　重做最关键的一步，先让三角形分开，再共享几何

想象把第 4 节的 `instances.gltf` 交给三种遍历逻辑。假设导入后的两个节点都引用场景网格 0，顶点仍在局部坐标系，且绘制时使用同一个外部世界矩阵。前两行是根据控制流推演的结果，最后一行由本项目实测。

| 遍历逻辑 | 上传网格次数 | 绘制次数 | 屏幕上会看到什么 |
|---|---:|---:|---|
| 每次都创建 Mesh，省略节点矩阵 | 2 | 2 | 两次绘制重合 |
| 每次都创建 Mesh，累乘节点矩阵 | 2 | 2 | 左右各一个三角形 |
| 只在首次引用时创建 Mesh，累乘节点矩阵 | 1 | 2 | 左右各一个三角形 |

这三行隔离了两个问题。**矩阵决定位置，缓存决定资源数量。** 如果只看截图，后两行几乎无法区分，所以需要同时检查网格表和像素。

下面是 [加载器核心循环](../src/gl_model_loader.cpp#L171) 的简化伪代码。读的时候留意“追加实例”这一行的缩进。

```text
访问节点(node, parent)
    当前矩阵 = parent × 节点局部矩阵
    对节点引用的每个三角网格 id
        如果 id 尚未上传
            解析或复用材质
            上传网格，记住 id 对应的下标
        追加实例(已记录的下标, 当前矩阵)
    对每个子节点
        访问节点(子节点, 当前矩阵)
```

**动手验证**　在 `uploadMesh(mesh)` 和 `instances_.push_back(...)` 各设一个断点，再运行双三角形。前者命中一次，后者命中两次。若把追加实例移进 `if (firstMesh)`，第二个三角形就会消失。若删除缓存但仍传递矩阵，位置正确，网格数检查会失败。

再想一步，两个不同的 `aiMesh` 即使顶点逐字节相同，也可能分配到不同编号。我们的缓存按编号复用明确的引用关系，不会主动寻找内容相同的网格。第 3 节的 `JoinIdenticalVertices` 则发生在单个网格内部，处理的是顶点复用。

### 8.3　什么情况下教程的选择更方便

- 教程 [Mesh](https://github.com/JoeyDeVries/LearnOpenGL/blob/master/includes/learnopengl/mesh.h#L37-L54) 保留顶点与索引数组，适合上传之后继续查看、修改或用于 CPU 计算。本项目在上传完成后释放临时数组，减少常驻副本，也失去了直接读回这些数组的便利。
- 官方仓库的 [导入参数](https://github.com/JoeyDeVries/LearnOpenGL/blob/master/includes/learnopengl/model.h#L50) 已请求平滑法线与切线空间，[顶点布局](https://github.com/JoeyDeVries/LearnOpenGL/blob/master/includes/learnopengl/mesh.h#L110-L131) 也为切线、副切线等属性留了位置。我们的 [Vertex](../include/gl_vertex.hpp) 目前只有位置、法线和 UV。学习法线贴图时，教程的这部分值得直接对照。
- 教程用带编号的采样器表达同类多张贴图。本项目每种用途只取第 0 张，使用固定的两个纹理单元。固定布局更容易配合当前多光源示例，遇到多层材质则要扩展材质表和着色器。

这些差异都可以在源码中找到。没有对两套程序做等条件计时，因此不能据此断言哪套加载更快或帧率更高。

<a id="tint"></a>

## 9　实验四 · 为什么贴上纹理之后，绿色材质变回了木头色

### 9.1　只改一个变量

把第 4 节的两个三角形加上 UV，给它们设置同一个 glTF 材质。让基础颜色系数 `baseColorFactor` 在白色 `[1,1,1,1]` 和绿色 `[0,1,0,1]` 之间切换。先不挂贴图做对照，再挂上项目自带的 [container2.png](../texture/2.lighting/container2.png) 重复一次。视角、光源、几何和金属度等参数保持一致。

[glTF 2.0 规范 §5.22.1–2](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#material-pbrmetallicroughness-basecolorfactor) 规定，基础颜色纹理的 RGB 需要从 sRGB 解码到线性空间，再乘以颜色系数。没有贴图时按白色采样。因此给木纹乘绿色系数，应当让基础颜色的红、蓝分量归零，绿色分量仍能看出纹路。最终屏幕像素还会受到光照和高光影响。

下表来自本机 Release 版 `ModelDemo --snapshot`。RGB 取自 960×800 的 PPM 图像，原点在左上角，采样位置为 `(270, 400)`。右列列出整张 PPM 的 SHA-256 前 12 位，比较时使用的是完整哈希值。

| 漫反射贴图 | 系数 | 采样 RGB | 文件哈希前缀 |
|---|---|---|---|
| 无 | 白 | (226, 227, 229) | `54A12349FBE3` |
| 无 | 绿 | (0, 227, 0) | `8E9CD0A70C58` |
| 木纹 | 白 | (47, 30, 19) | `87D1ADA2E5D4` |
| 木纹 | 绿 | (47, 30, 19) | `87D1ADA2E5D4` |

**关键观察**　无贴图时颜色切换生效，有贴图时两张输出完全相同。第一组证明文件里的颜色能够到达渲染路径，第二组把排查范围缩小到了有图和无图的分支。跨设备可能出现像素差异，应比较同一环境下的配对结果。

<details>
<summary>复现实验 · 在仓库根目录运行以下 PowerShell 7 代码</summary>

先执行 `cmake --build out/build/windows-msvc --config Release --target ModelDemo`。脚本在 `out/` 下新建独立目录，保存四个 glTF 文件和对应截图。它直接读取仓库里的 `instances.gltf`，无需下载素材。

```powershell
$demo = (Resolve-Path .\out\build\windows-msvc\Release\ModelDemo.exe).Path
$g = Get-Content .\model\instances.gltf -Raw | ConvertFrom-Json -AsHashtable
$prim = $g.meshes[0].primitives[0]
$prim.attributes.TEXCOORD_0 = 1
$prim.material = 0

# 三个 UV (0,1)、(1,1)、(0.5,0)，共 6 个小端 float
$g.buffers += @{byteLength=24; uri='data:application/octet-stream;base64,AAAAAAAAgD8AAIA/AACAPwAAAD8AAAAA'}
$g.bufferViews += @{buffer=1; byteLength=24}
$g.accessors += @{bufferView=1; componentType=5126; count=3; type='VEC2'}
$g.images = @(@{uri='../../texture/2.lighting/container2.png'})
$g.textures = @(@{source=0})
$pbr = @{metallicFactor=0; roughnessFactor=1; baseColorTexture=@{index=0}}
$g.materials = @(@{pbrMetallicRoughness=$pbr})

$dir = New-Item -ItemType Directory -Path ("out/tint-" + [guid]::NewGuid().ToString('N'))
Push-Location $dir.FullName
try {
    foreach ($name in 'white','green','solidWhite','solidGreen') {
        if ($name -like 'solid*') { $pbr.Remove('baseColorTexture') }
        $pbr.baseColorFactor = @(1,1,1,1)
        if ($name -like '*green') { $pbr.baseColorFactor = @(0,1,0,1) }
        $g | ConvertTo-Json -Depth 16 | Set-Content "$name.gltf" -Encoding utf8
        & $demo --snapshot "$name.gltf"
        if ($LASTEXITCODE) { throw "$name failed" }
        Copy-Item model.ppm "$name.ppm"
        # 适用于示例默认的 960×800 PPM，左上角为原点，读坐标 (270,400) 的像素
        $raw = [IO.File]::ReadAllBytes((Resolve-Path model.ppm))
        $i = $raw.Length - 3 * (960 * 800 - 400 * 960 - 270)
        Write-Output "$name RGB $($raw[$i..($i+2)]) SHA256 $((Get-FileHash model.ppm).Hash)"
    }
    Write-Output $dir.FullName
} finally {
    Pop-Location
}
```

</details>

### 9.2　沿数据流找到丢失的值

1. **导入器交出了什么？** [Assimp 6.0.6 的 glTF 导入器](https://github.com/assimp/assimp/blob/v6.0.6/code/AssetLib/glTF2/glTF2Importer.cpp#L234-L242) 把基础色系数写入基础色与兼容的漫反射颜色属性。可在 [TextureCache::read](../src/gl_model_loader.cpp#L140) 读完 `AI_MATKEY_COLOR_DIFFUSE` 后检查 `diffuse`。
2. **加载器留下了什么？** [resolve](../src/gl_model_loader.cpp#L115) 只在贴图缺失或解码失败时调用 `solid(fallback)`。贴图存在时返回纹理索引。[ModelMaterial](../include/gl_model.hpp#L12) 没有单独的颜色系数字段，颜色到这里就丢失了。
3. **着色器能看到什么？** [现有片段着色器](../shader/0.test_min/1.cast_spot_light.fs) 使用 `material.diffuse` 的采样值，CPU 没有传给它额外的颜色系数。只换文件解析库无法让这条路径自动恢复。

### 9.3　下一步如何修正

以下是设计练习，当前提交仍保留表中的行为。可以先在现有光照公式里实现颜色调制，暂时不必引入完整 PBR。

| 环节 | 建议修改 | 要防止的错误 |
|---|---|---|
| 导入 | 为 glTF 基础色保留独立的 `baseColorFactor`，缺省值为白。两份不同颜色的材质可以共享同一张图 | 把调色结果烘进共用贴图，导致另一个材质也变色 |
| 缺图处理 | 采用“白色 1×1 纹理 × 材质色”，缺失文件继续记录警告 | 同时保留旧的纯色纹理又乘相同颜色，会让 0.5 变成 0.25 |
| 上传 | 在 `ModelMaterial` 中保存系数，由 [Model::draw](../include/gl_model.hpp#L37) 逐实例上传。地面与箱子沿用 [setMaterial](../include/gl_lighting.hpp#L111)，为它们传入白色系数 | 新增 uniform 没有赋值时默认是零，旧场景会变黑 |
| 采样 | 区分颜色图与数据图。基础色贴图使用合适的 sRGB 内部格式或等效的解码，在线性空间调制。法线和粗糙度保持线性 | [forceRGBA](../include/gl_texture.hpp#L60) 只处理通道布局，不能代替颜色空间转换。同一文件若以不同颜色空间上传，缓存键也要区分 |
| 光照 | 在片段入口计算一次调制后的颜色，将结果传给环境光和各盏灯的漫反射计算 | 仅改环境光会让直射光照亮的区域仍呈现原色。镜面反射继续走独立路径 |

只看线性 RGB，目标计算可以写成下面的 GLSL 片段。这里假定采样器已经返回线性值，且新 uniform 已由 CPU 设置。

```glsl
vec3 texel = texture(material.diffuse, TexCoords).rgb;
vec3 albedo = texel * material.baseColorFactor;
```

**完成标准**　重跑四组实验。白色系数应保留贴图，绿色系数应保留纹理明暗并调制颜色。再加一个没有贴图、系数为 0.5 的灰色案例，关闭直接光照，用单位环境光检查线性结果，以捕获重复相乘。最后切回原多光源示例，确认箱子和地面未受影响。

<a id="choices"></a>

## 10　什么时候值得换加载方案

**当前建议是保留 Assimp 和现有 Mesh。** 第 9 节的问题发生在项目自己的材质转换过程中。只要 `ModelMaterial` 仍然丢弃颜色系数，改用其他解析器也会得到同样的结果。选择下一步时，先说清楚想解决哪一个问题。

### 10.1　按学习目标选择工具

| 学习目标 | 合适的方案 | 可以学到什么 | 需要自己承担什么 |
|---|---|---|---|
| 理解面和索引 | 手写能读 [quad.obj](../model/quad.obj) 的小解析器 | 将位置、UV、法线的索引组合成 GPU 顶点 | 需要自己定义支持的语法范围。若扩展为通用 OBJ 读取器，还要处理负索引、不同面格式和多边形 |
| 只需要 OBJ / MTL，想减少依赖 | [TinyObjLoader](https://github.com/tinyobjloader/tinyobjloader) | 从 OBJ 的索引和材质生成自己的顶点表。C++ 版本可通过单头文件接入 | 仍需处理顶点组合、材质映射和上传，也不能直接替代 glTF 节点实验 |
| 继续学习 OpenGL，同时导入不同格式 | [Assimp](https://github.com/assimp/assimp) | 将多个来源统一到 `aiScene`，复用现有遍历、三角化和上传代码 | 需要确定各格式的材质如何映射到当前着色器，并测试转换后的效果 |
| 专门研究 glTF / GLB 和 PBR | [fastgltf](https://github.com/spnda/fastgltf) | 沿 `primitive → accessor → bufferView → buffer` 理解数据的类型、步长与偏移。[Accessor 工具](https://fastgltf.readthedocs.io/latest/tools.html) 可以帮助读取和转换数据 | 需要自行接入资源路径、GPU 上传和相应的着色器。可以先仅为 glTF 增加一条对照路径 |
| 减少大型资产的运行期工作 | [meshoptimizer 与 gltfpack](https://github.com/zeux/meshoptimizer/blob/master/gltf/README.md) | 把顶点重排、量化、网格合并和简化等工作放到构建阶段 | 增加资源构建步骤。合并或裁剪节点可能影响层级，启用压缩前还需确认运行时支持对应扩展 |

离线处理与运行时导入可以同时使用。例如，把美术源文件导出成 glTF，再由工具生成优化过的 GLB，运行时读取这个 GLB。若需要多个细节层次，可以离线生成不同精度的网格，另行设计运行时切换规则。只有通用格式难以满足已经测出的需求时，才值得承担自定义二进制格式的版本兼容和工具维护成本。

### 10.2　保留当前结构时，怎样逐步扩展

**第一步，先用一个模型看懂法线。** 风车屋顶有清楚的折角，适合观察面法线。再用缺少法线的圆柱对照平滑法线。把片段输出临时换成 `vec4(normalize(Normal) * 0.5 + 0.5, 1.0)`，相邻面的颜色是否连续就能直接看见。

当前 [导入选项](../src/gl_model_loader.cpp#L155) 写在 `load` 内。后续可以引入如下配置，让调用者表达需求。下面的接口尚未加入项目。

```cpp
enum class MissingNormals { Flat, Smooth };

struct ModelLoadOptions {
    MissingNormals missingNormals = MissingNormals::Flat;
    bool flipUVs = true;
    bool generateTangents = false;
};
```

[Assimp 的后处理定义](https://github.com/assimp/assimp/blob/v6.0.6/include/assimp/postprocess.h) 要求 `GenNormals` 和 `GenSmoothNormals` 互斥，枚举可以在接口层避免同时打开两者。两项针对缺失法线，已有法线的模型可能看不出变化。开启 `CalcTangentSpace` 后还需要检查 UV 与切线是否可用，扩展 Vertex、VAO 属性和顶点着色器。只加开关，片段着色器仍然收不到切线空间信息。

**第二步，需要后台加载时再拆开 CPU 与 GPU。** 当前 [ModelLoader::load](../src/gl_model_loader.cpp#L155) 同时解析、解码并创建 GL 对象，因此调用线程需要有效的 OpenGL 上下文。可以保留现有 `load(path)` 作为便捷入口，内部逐渐改成以下两步。

```text
文件 → ModelImporter → ModelData                         CPU 阶段
                       顶点、索引、像素、材质、节点矩阵
                            ↓ 转移所有权
                     ModelUploader → Model → draw       有 GL 上下文的线程
```

`ModelData` 必须拥有导入结果，避免在 Importer 析构后继续引用场景指针。分离后可先在没有窗口的环境测试三角化、材质映射和矩阵，再用 `ModelDemo --snapshot` 检查上传后的画面。代价是中间数据占用内存，还需要决定加载任务取消时由谁清理。并行解码前应处理 [stb 的全局翻转设置](../include/gl_texture.hpp#L159)，避免多个任务互相改变解码方向。

**第三步，按重复发生的位置挑选优化。**

| 看到的现象 | 先做什么 | 用什么指标决定是否继续 |
|---|---|---|
| 一个模型中多个节点引用同一网格 | 保留现有编号缓存 | `meshes().size()` 与 `instances().size()` 分开计数 |
| 场景里要摆放 100 栋相同的房子 | 循环外只加载一次，循环内给 `house.draw(program, world)` 传不同矩阵 | 检查加载次数和显存占用。若每栋有 3 个实例，逐次提交仍有 300 次绘制 |
| 重复物体使 CPU 忙于提交绘制 | 按几何、材质和渲染状态分组，学习 [LearnOpenGL Instancing](https://learnopengl.com/Advanced-OpenGL/Instancing) | 比较绘制调用数与 CPU 提交耗时，确认画面一致 |
| 不同模型反复解码同一图片 | 把文件缓存移到场景资源管理器，明确句柄的共享与释放时机 | 统计缓存命中、峰值显存和场景卸载后仍存活的对象 |
| 大文件首次打开很慢 | 分别测量文件解析、图像解码、GPU 上传与首帧等待，再挑最耗时的一段优化 | 使用同一批资产、相同输出质量和 Release 配置，分开记录冷启动和重复加载。只测到 GL 调用返回时，应标明这是 CPU 提交时间 |

### 10.3　这节课学到哪里可以继续

能独立解释这三个结果，就可以带着当前加载器继续学习。

1. **4 个顶点、6 个索引**　能从 OBJ 的一行面定义推到 EBO 的字节数。
2. **1 份几何、2 个实例、2 次绘制**　能指出哪一行决定位置，哪一行决定是否再次上传。
3. **1 张共享贴图、2 个不同材质**　能指出纹理下标、纹理单元和颜色系数分别应该保存在什么地方。

建议先做颜色调制与法线对照实验，再进入 [深度测试](https://learnopengl.com/Advanced-OpenGL/Depth-testing)、模板测试、混合、面剔除和帧缓冲。用同一座风车练习模板描边，用一排风车练习实例化，再逐步加入法线贴图、阴影与 HDR。学到 [PBR](https://learnopengl.com/PBR/Theory) 时，可以用同一份 glTF 资产对照 Assimp 和 fastgltf 的材质数据。需要加载大型场景时，再用计时结果决定是否拆分线程或引入离线转换。
