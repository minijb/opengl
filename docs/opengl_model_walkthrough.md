# 跟读 Model 加载 · 从四个顶点到两个实例

打开 [model_demo.cpp](../src/model_demo.cpp#L58)，先找两行相隔很远的代码。

```cpp
const auto model = t::ModelLoader::load(path);  // 进入主循环之前
// …
model.draw(program, world);                     // 每一帧
```

这两行之间，读模型文件的 `Importer` 已经析构，装顶点的临时数组也已经释放。**下一帧究竟靠什么把模型画回来？** 沿着这个问题读，你会知道 `Model` 必须留下哪些数据，以及为什么有些东西只需要创建一次。

| 想做什么 | 建议路线 |
|---|---|
| 先补齐基础 | [1 · Buffer、VAO 和纹理](#basics) → [2 · 从 Mesh 推导 Model](#design) |
| 想象数据在内存中的模样 | [3 · Assimp 的场景和 Model 的四张表](#data) → [4 · 手算节点变换](#math) |
| IDE 已经打开，想跟着走 | [5 · 沿调用顺序下断点](#walk) → [6 · 追踪同一张贴图](#textures) |
| 想自己改一处，再从头写 | [7 · 修改、验证和排错](#change) → [8 · 合上源码重写](#rebuild) |
| 只想查某个量 | [末页 · 下标、单位和生命周期](#lookup) |

先用 [quad.obj](../model/quad.obj) 看清一次绘制，再把同一套办法用在 [instances.gltf](../model/instances.gltf) 的左右两个三角形上。最后用 [风车材质](../model/windmill/windmill.mtl) 检验共享是否有效。三个文件可以单独打开，阅读时不必先编译。需要运行时跳到[调试准备](#run)。

**跟读时把这张图放在手边。** 左边的数字是加载一次双实例文件时的调用次数，右边按一帧计算。

```text
加载一次                                    每帧画一次模型
1 × ModelLoader::load                       1 × Model::draw
├─ 1 × Importer::ReadFile                   ├─ 2 × 取实例、选几何和材质
└─ 3 × visit   (parent / left / right)      ├─ 2 × 更新 model 矩阵
   ├─ 1 × TextureCache::read                ├─ 2 × 设置材质，每次绑定两张纹理
   ├─ 1 × uploadMesh → Mesh 构造            └─ 2 × Mesh::draw
   └─ 2 × instances_.push_back                 └─ 2 × glDrawElements
```

若你正在 [第 176 行](../src/gl_model_loader.cpp#L176) 附近来回跳，先读[两次访问的表格](#visits)，再看[断点顺序](#breakpoints)。只盯住一个变化就够了。第二次到达网格 0 时，几何数量不变，实例数量增加。

<a id="basics"></a>

## 1　一个四边形要交给 OpenGL 哪些数据？

### 1.1　先当一次 GPU，取出一个顶点

看 [quad.obj 的最后一行](../model/quad.obj#L13)。`f 1/1 2/2 3/3 4/4` 描述了一个四边形。斜杠两侧分别是位置编号和 UV 编号，均从 1 开始。Assimp 把面拆成两个三角形，输出从 0 开始的索引。此时四个角能共用四条完整的顶点记录。

```text
v3 ┌────────────────┐ v2       顶点表                 两个三角形的索引示意
   │             ╱  │          v0  (-1,-1,0)          0  1  2
   │          ╱     │          v1  ( 1,-1,0)          0  2  3
   │       ╱        │          v2  ( 1, 1,0)
   │    ╱           │          v3  (-1, 1,0)
v0 └────────────────┘ v1
```

图里的对角线和编号用来演算。调试时以 `mesh.mFaces` 为准。**四条记录回答“有哪些顶点”，六个索引回答“按什么顺序组成两个三角形”。**

把鼠标停在 [uploadMesh 的返回语句](../src/gl_model_loader.cpp#L63)。这里把两段内存交给 `Mesh`，还有三行很像的花括号。先看其中一行。

```cpp
{2, 2, sizeof(Vertex), offsetof(Vertex, texCoords)}
```

两个 `2` 各管什么？假设刚从索引表读到 `2`，要取出这个顶点的 UV。把它们分开读。

| 数值 | 来源 | 含义 |
|---|---|---|
| 索引值 `2` | 索引缓冲里的一个整数 | 选第 3 条顶点记录 |
| 第一个 `2` | [属性描述](../include/gl_mesh.hpp#L35)的 `index` | 送往顶点着色器的 [location 2](../shader/0.test_min/1.cast_spot_light.vs#L4) |
| 第二个 `2` | 属性描述的 `size` | 连读两个浮点数，分别是 U 和 V |

[Vertex](../include/gl_vertex.hpp#L9) 把同一个顶点的位置、法线和 UV 连在一起。按当前默认布局，一个 `float` 占 4 字节。

```text
              position          normal             texCoords
字节偏移      0                 12                 24        32
              | x   y   z       | nx  ny  nz       | u   v   | 下一条记录 …
属性槽          0                 1                  2
```

所以 UV 起点是 `2 × 32 + 24 = 88`，读的是第 88 到 95 字节（从 0 计）。`stride` 表示相邻两条记录的间隔，`offset` 表示字段在一条记录里的起点。源码使用 `sizeof` 和 `offsetof`，即使将来结构体对齐方式改变，偏移也跟着变。

> **停下来算一次**　索引值换成 3，法线从哪里读？先选顶点，再选字段，得到 `3 × 32 + 12 = 108`，连读 3 个浮点数。读到这里，你已经能自己写出第二行属性配置。

### 1.2　Buffer 管字节，VAO 记录取法

可以把上面的计算拆成三个问题。数据在哪？顶点以什么顺序出现？看到一串字节怎么知道哪些是 UV？

| 这里的对象 | 留下什么 | 四边形的具体内容 |
|---|---|---|
| VBO，顶点缓冲 | 按 `Vertex` 排列的字节 | `4 × 32 = 128` 字节 |
| EBO，索引缓冲 | 从零开始的顶点下标 | `6 × sizeof(GLuint) = 24` 字节 |
| VAO，顶点数组对象 | 启用的属性槽、各槽的缓冲来源与读取格式、EBO 绑定等状态 | 三个槽共用一个 VBO，另关联一个 EBO |

**VBO 和 EBO 在这里都是 [Buffer](../include/gl_buffer.hpp#L26) 类型。** `glGenBuffers` 取得名字，`bind(target)` 选择接下来要操作的对象，`upload` 先绑定再用 `glBufferData` 为它建立数据存储并传入内容。`GL_STATIC_DRAW` 提示驱动这批数据会多次用于绘制。若只想改已有存储中的一段，可用 [uploadSub](../include/gl_buffer.hpp#L48)，偏移和长度都按字节算。

把 [Mesh 构造函数](../include/gl_mesh.hpp#L79) 和 [VertexArray::attribute](../include/gl_vertex_array.hpp#L61) 展开，本例的关键调用如下。为便于观察，只写出 UV 一个槽，省略对象创建、位置和法线配置及参数检查。

```cpp
glBindVertexArray(vao);
glBindBuffer(GL_ARRAY_BUFFER, vbo);
glBufferData(GL_ARRAY_BUFFER, vertexBytes, vertices, GL_STATIC_DRAW);

glEnableVertexAttribArray(2);
glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                      reinterpret_cast<const void*>(offsetof(Vertex, texCoords)));

glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
glBufferData(GL_ELEMENT_ARRAY_BUFFER, indexBytes, indices, GL_STATIC_DRAW);
glBindVertexArray(0);
```

这里有两种“记住绑定”的时机。先把 `vao` 想象成当前正在编辑的表格。

1. `glBindBuffer(GL_ARRAY_BUFFER, vbo)` 选好来源。当执行 `glVertexAttribPointer` 时，OpenGL 才把**此刻的来源**和格式一起记到当前 VAO 的槽 2。以后换绑另一个 `GL_ARRAY_BUFFER`，已写好的槽 2 仍然指向原 VBO。
2. `glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo)` 直接写当前 VAO 的索引缓冲绑定。若在这个 VAO 仍绑定时把 EBO 解绑为 0，就会清掉这项记录。这解释了为什么构造函数最后直接解绑 VAO。

下一帧来到 [Mesh::draw](../include/gl_mesh.hpp#L97)，只需恢复 VAO，程序就能再次按原来的方式读取数据。

```cpp
glBindVertexArray(vao);
glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
```

从关联的 EBO 开头（`nullptr` 表示字节偏移 0）读取 **6 个**无符号整数，三个一组。把上传时的 24 字节误填到这里会越界读取。`Mesh` 也支持无索引的 `glDrawArrays`，当前模型加载路径使用有索引的分支。

> **自测**　只移动整个物体时，需要重新上传 128 字节吗？不用。顶点仍保留在原来的局部坐标系里，绘制前改 `model` 矩阵即可。这正是第 2 节可以共用几何的原因。

### 1.3　纹理在什么时候参与绘制？

现在顶点已经有 UV。UV 是二维坐标，贴图保存颜色。顶点着色器把 UV 交给下一阶段，光栅化时会为三角形内的片段插值，片段着色器用插值后的坐标采样。**切换 VAO 能恢复 UV 的取法，当前使用哪张图片还要单独指定。**

打开 [quad.mtl](../model/quad.mtl#L5)。`map_Kd` 指向 4×4 渐变图，控制漫反射颜色。`map_Ks` 指向 8×8 棋盘图，控制镜面反射强度。跟着渐变图走两遍。

**加载时，图像变成纹理对象。** [fromFile](../include/gl_texture.hpp#L155) 用 stb_image 解码，得到宽、高和一段像素。这里请求 RGBA，渐变图的基础层有 `4 × 4 × 4 = 64` 字节输入。[Texture2D 构造函数](../include/gl_texture.hpp#L87) 用 `glTexImage2D` 上传，随后可以释放解码内存。纹理对象还带着这个项目设置的采样参数。

| 采样问题 | 这个项目的默认设置 |
|---|---|
| UV 超出 0 到 1 怎么办？ | `GL_REPEAT` 周期重复，例如 1.25 回到 0.25 |
| 图片被放大怎么办？ | `GL_LINEAR` 在邻近 texel（纹理像素）间插值 |
| 图片在远处缩得很小怎么办？ | 生成 mipmap，即一组逐级缩小的图。`GL_LINEAR_MIPMAP_LINEAR` 在相邻两级分别取样再插值 |

**绘制时，指定着色器到哪个单元找图。** 假想某个材质的 `diffuseIndex = 5`，`textures_[5].handle() = 17`，`diffuseUnit = 0`。特意让三个数不同，这样容易看出它们各自的用途。

```text
CPU                                      OpenGL                         GLSL
textures_[5] ── 取对象名 17 ──→ 纹理单元 0 的 GL_TEXTURE_2D ←── material.diffuse = 0
                                          ↑                             │
                                      纹理对象 17          texture(material.diffuse, UV)
```

对应 [setMaterial](../include/gl_lighting.hpp#L111) 和 [Texture2D::bind](../include/gl_texture.hpp#L105) 的简化展开如下。这里假设对应的 `program` 已经启用。

```cpp
program.setInt("material.diffuse", 0); // sampler uniform 记录单元号
glActiveTexture(GL_TEXTURE0 + 0);       // 选择接下来要编辑的单元
glBindTexture(GL_TEXTURE_2D, 17);       // 让这个单元引用对象 17
```

镜面贴图用单元 1。把 `17` 写进 sampler，着色器就会尝试从单元 17 取图。即使 C++ 下标、GL 对象名、单元号偶尔相同，也要追问这个数由谁分配、将交给哪个函数。

**为什么还要设置灯光？** [片段着色器](../shader/0.test_min/1.cast_spot_light.fs#L70) 把漫反射采样乘到漫反射光照项上，把镜面采样乘到高光项上。测试会单独打开白色环境光，利用[环境光这一行](../shader/0.test_min/1.cast_spot_light.fs#L122)直接观察渐变图，避免高光和光源方向干扰判断。

> 想继续读底层封装，可以单独看 [Mesh 与 Shader 笔记](Mine/02.mesh_shader.md) 和 [Texture 笔记](Mine/03.texture.md)。下面只需记住三件事。Buffer 保存字节，VAO 记录如何读几何，纹理单元负责把选中的图片交给 sampler。

<a id="design"></a>

## 2　设计推导 · 如果只给你一个能画的 Mesh

先合上 [gl_model.hpp](../include/gl_model.hpp)。设想你已经能写 `triangle.draw()`，现在要支持 [instances.gltf](../model/instances.gltf#L5)。文件只给了一份三角形，要求左边画一个，右边再画一个。会先写哪几行？

### 2.1　先把两个位置写死

```cpp
// 示意。假设程序和材质已设置好，left、right 都是算好的矩阵。
program.setMat4("model", world * left);
triangle.draw();
program.setMat4("model", world * right);
triangle.draw();
```

两次调用之间只有矩阵在变。给两个位置各造一个 `Mesh` 也能画，但会重复上传同一份顶点和索引。先把变化的部分提取到数组，就能用一个循环表达同样的意思。

```cpp
for (const auto& pose : poses) {
    program.setMat4("model", world * pose);
    triangle.draw();
}
```

现在往场景里加一个正方形。光有 `pose` 已经无法判断这次该画三角形还是正方形，于是给每个位置补一个下标。打开 [MeshInstance](../include/gl_model.hpp#L24) 进行对照。

```cpp
struct MeshInstance {
    std::size_t meshIndex;   // 选哪份几何
    glm::mat4 nodeToModel;   // 放在模型里的什么位置，朝哪个方向，多大
};
```

**把“每次出现都可能不同”的信息放进实例。** 这里的实例描述一次出现。当前实现仍逐个提交绘制，因此两个实例调用两次 `glDrawElements`。硬件实例化绘制需要另行提供每个实例的数据并改变提交方式。

### 2.2　再让不同的部件使用不同的材质

把三角形换成风车。塔身和叶片的表面不同，门廊和旗帜又恰好共用一张图片。每多一个需求，问一次“哪两份数据可以独立变化”。

| 新需求 | 最直接的办法有什么代价 | 当前项目的选择 |
|---|---|---|
| 一个模型含多个几何部件 | 只存一个 `Mesh`，无法逐部件选择材质 | [SubMesh](../include/gl_model.hpp#L18) 把 `Mesh geometry` 和 `materialIndex` 配对 |
| 多份几何用同一材质 | 每份拷一整套材质，修改要找多处 | 让多个 `SubMesh` 指向同一条材质记录 |
| 两种材质共用贴图，但高光不同 | 按图片合并材质会丢掉高光差异 | [ModelMaterial](../include/gl_model.hpp#L12) 各存参数，图片用纹理下标共享 |
| 某种材质只有颜色，没有文件 | 给着色器再写一条纯色分支会增加状态组合 | 用 1×1 纹理装一个颜色，沿用同一套取样代码 |

这样就推导出了 [Model 的四个 vector](../include/gl_model.hpp#L60)。沿着绘制时查找的方向读，顺序刚好和成员声明顺序相反。

```text
instances_[i]    meshIndex ─────────┐      nodeToModel ───────────→ model 矩阵
                                    ↓
meshes_[m]       materialIndex ─────┐      geometry ──────────────→ VAO、VBO、EBO
                                    ↓
materials_[a]    diffuseIndex ──────┐      settings ──────────────→ 单元号、高光指数
                 specularIndex ───┐ │
                                  ↓ ↓
textures_[t]     Texture2D ───────────────────────────────────────→ 纹理对象
```

**设计取舍**　当前材质下标跟着 `SubMesh`。让左边变红、右边保持原色时，直接改共享材质会两边一起变。这个限制告诉我们下一步该在哪里加字段，[第 7 节](#override) 会实际走一遍。

### 2.3　加载逻辑放在哪？

每帧绘制只需要上面四张表和调用方传来的数据。文件路径怎么解码、Assimp 如何拆面、图片读失败怎么办，都只在加载时出现。因此项目把入口分开。

- [ModelLoader::load](../include/gl_model_loader.hpp#L9) 负责从文件建立一份可以绘制的模型。它在构造过程中能写入私有成员，见 [friend class ModelLoader](../include/gl_model.hpp#L57)。
- [Model::draw](../include/gl_model.hpp#L37) 负责读表并提交绘制。相机、光源和使用哪个程序由调用方决定，同一模型可以带着不同的 `world` 再画一遍。
- [Mesh::draw](../include/gl_mesh.hpp#L97) 只处理几何的提交。它无须知道“这片叶子来自哪个文件”。

> **合上代码试一下**　要把整个风车放到广场的三个位置，能否只加载一次？可以。保留同一个 `Model`，传入三个不同的 `world` 分别调用 `draw`。若只让叶片转动，需要更细的部件信息。当前加载器把节点树展开了，后面会看到它丢掉了哪些信息。

<a id="data"></a>

## 3　数据跟踪 · 从 Assimp 的树走到 Model 的四张表

### 3.1　先辨认两个同名的 mMeshes

[ReadFile](../src/gl_model_loader.cpp#L156) 返回的 `aiScene` 同时有一棵节点树和几张资源表。节点树回答“在哪里出现”，资源表回答“引用的内容是什么”。下面是这次用项目的 Assimp 6.0.6 和相同导入选项读取 `instances.gltf` 的结果。

```text
aiScene
├─ mRootNode → parent                    mNumMeshes = 0
│              ├─ left   mMeshes = [0] ─┐
│              └─ right  mMeshes = [0] ─┤
├─ mMeshes[0]    ←──────────────────────┘
│  └─ aiMesh     mNumVertices = 3，mNumFaces = 1，mMaterialIndex = 0
└─ mMaterials[0] → aiMaterial (DefaultMaterial)
```

把 [取出 mesh 的两行](../src/gl_model_loader.cpp#L172) 分开看。以下用显式类型展开 `auto`。

```cpp
const unsigned id = node.mMeshes[i];            // 从节点拿一个编号
const aiMesh& mesh = *scene->mMeshes[id];        // 从场景拿指针，再解引用
const unsigned mat = mesh.mMaterialIndex;         // 编号属于场景材质表
const aiMaterial& material = *scene->mMaterials[mat];
```

| 对象 | 此处要认出的数据 | 读代码时容易忽略的事 |
|---|---|---|
| `aiScene` | `mRootNode`、`mMeshes`、`mMaterials` | 资源总数和场景里出现的次数可以不同 |
| `aiNode` | `mTransformation`、`mChildren`、`mMeshes` | 可以只传递变换，也可以一次引用多份网格 |
| `aiMesh` | `mVertices`、`mNormals`、`mTextureCoords[0]`、`mFaces` | 第一个 `[0]` 表示第 0 套 UV，接下来的 `[i]` 才选顶点 |
| `aiFace` | `mNumIndices`、`mIndices` | 这些下标指向当前网格的顶点，与场景网格编号无关 |
| `aiMaterial` | 颜色、贴图引用、高光参数 | 一条贴图引用仍需解析为外部文件或内嵌数据 |

如果只遍历 `scene->mMeshes`，这一例会只看到一个三角形，左右两个位置都无从得知。反过来，若用 `if (!node.mNumMeshes) return;` 提前退出，根节点就会截断整棵树。**可以让网格循环执行零次，子节点循环仍须继续。**

### 3.2　四边形揭示了为什么需要“旧编号 → 新下标”

[quad.obj](../model/quad.obj#L12) 使用 `Gradient`。这次导入时 `scene->mNumMaterials == 2`，其中网格实际引用 `scene->mMaterials[1]`。加载器只收录被可绘制网格用到的材质。

```text
Assimp                                    Model
mMaterials[0]   没有被这个网格引用          materials_ 初始为空
mMaterials[1]   Gradient  ───────────────→ materials_[0]  Gradient 的绘制参数
                       materialIndices 中记录 1 → 0
```

现在回到 [这几行](../src/gl_model_loader.cpp#L176)。用 `mat = 1` 代入，`model.materials_.size()` 最初为 0，因此第一次插入得到 `entry->second == 0`。`SubMesh` 保存这个 0。若直接把 `mat` 塞进去，绘制时就会用下标 1 访问一张只有一行的表。

网格同理。假设按遍历顺序先遇到网格 7，再遇到网格 2，然后又遇到 7，最终映射为 `7 → 0`、`2 → 1`，实例里的下标依次为 `0, 1, 0`。这个假设用来解释乱序情况，实际双实例文件只用到编号 0。

<a id="visits"></a>

### 3.3　跟着左右两个节点，看哪些容器增长

回到 `instances.gltf`。下面把每次访问结束后的状态停住。两个临时映射只在 `load` 内有效，右边四列随模型保留。

| 刚完成的动作 | `meshIndices` | `materialIndices` | 几何数 | 材质数 | 纹理数 | 实例数 |
|---|---|---|---:|---:|---:|---:|
| 根节点处理完自己的网格，尚未进入子节点 | 空 | 空 | 0 | 0 | 0 | 0 |
| `left` 第一次遇到 0 | `0 → 0` | `0 → 0` | 1 | 1 | 2 | 1 |
| `right` 再次遇到 0 | `0 → 0` | `0 → 0` | 1 | 1 | 2 | 2 |

为什么没有图片也有两张纹理？默认材质的漫反射色和镜面色各生成了一张 1×1 纹理。为什么没有第二份几何？第二次查询 `meshIndices` 直接得到旧下标。模型返回时，调试器里能看到下面这些关系。

```text
instances_[0] = { meshIndex = 0, nodeToModel = 左矩阵 } ──┐
instances_[1] = { meshIndex = 0, nodeToModel = 右矩阵 } ──┴─→ meshes_[0]
                                                            geometry  (3 顶点，3 索引)
                                                            materialIndex = 0
                                                                   ↓
materials_[0] = { diffuseIndex = 0, specularIndex = 1, settings = {0, 1, 32} }
                      ↓                    ↓
                 textures_[0]         textures_[1]
```

**下标能保持有效的前提**　当前代码只在末尾追加。`vector` 扩容时元素地址可能变，原先的第 0 项仍是第 0 项。将来若对 `meshes_` 排序或删除中间一项，必须同步修正实例下标。要优化绘制顺序，可以另排序一份绘制列表。

### 3.4　Assimp 已经做了多少工作？

观察 [ReadFile 的标志组合](../src/gl_model_loader.cpp#L156)。这些标志合起来指定所需处理，书写顺序不表示 Assimp 的内部执行顺序。

| 标志（省略 `aiProcess_`） | 对后来代码的影响 |
|---|---|
| `Triangulate` | 把多边形面拆成三角形。四边形由此得到两个面 |
| `SortByPType` | 按图元类型拆分，随后项目的位掩码判断跳过非三角网格 |
| `GenNormals` | 缺失时生成面法线。相邻面在折角处可能需要不同的顶点记录 |
| `JoinIdenticalVertices` | 尝试合并属性相同的顶点。UV 接缝两侧即使位置相同也可能要分开 |
| `FlipUVs` | 翻转 UV 的 V 分量。这个 OBJ 的左下角 `(0,0)` 进入 `uploadMesh` 时变成 `(0,1)` |
| `ValidateDataStructure` | 检查导入结构。项目仍单独检查所需属性、面长与索引范围 |

把 [uploadMesh 的循环](../src/gl_model_loader.cpp#L42) 当作一次按下标配对。四边形在当前环境下得到如下数据，正好能回去检验第 1 节的字节计算。

| `i` | `mVertices[i]` | `mNormals[i]` | `mTextureCoords[0][i]` 的 xy |
|---:|---|---|---|
| 0 | (−1, −1, 0) | (0, 0, 1) | (0, 1) |
| 1 | (1, −1, 0) | (0, 0, 1) | (1, 1) |
| 2 | (1, 1, 0) | (0, 0, 1) | (1, 0) |
| 3 | (−1, 1, 0) | (0, 0, 1) | (0, 0) |

第 88 字节开始的两个浮点数就是 `(1,0)`。两张面的索引依次为 `(0,1,2)` 和 `(0,2,3)`。换到没有 UV 的双实例文件，`HasTextureCoords(0)` 为假，代码用零向量补齐。若此时强行套一张图，三个顶点都取同一个 UV，整片三角形可能看起来只有一种颜色。

<a id="math"></a>

## 4　数学跟读 · 为什么右移 1，最后只移动了 0.5？

### 4.1　先给每个矩阵写上输入和输出

[原始节点](../model/instances.gltf#L6) 的父节点整体缩小一半，再向上移动 0.15。两个子节点各在父节点的坐标里沿 x 移动 1，方向相反。下面用列向量，矩阵靠近向量的一侧先作用。

```text
网格上的局部点 p
      │ local      当前节点 → 父节点
      ▼
父节点坐标里的点
      │ parent     父节点 → 整个模型
      ▼
模型坐标里的点       nodeToModel = parent × local
      │ world      整个模型 → 场景的世界坐标
      ▼
世界坐标里的点       shader 的 model = world × nodeToModel
      │ view       世界 → 相机
      │ projection 相机 → 裁剪空间
      ▼
gl_Position         随后还有透视除法和视口变换
```

[visit 的第二行](../src/gl_model_loader.cpp#L170) 里，`parent` 已经包含上面所有祖先的变换。根节点用单位矩阵作为传入的 `parent`。处理完当前节点，把算好的 `transform` 传给每一个孩子。走回右侧兄弟时，仍从共同的父矩阵开始，左侧的平移不会混进来。

### 4.2　先算原点，再算一个真实顶点

记 `T` 为平移，`S` 为缩放。父节点的矩阵是 `P = T(0, 0.15, 0) × S(0.5)`，左右子节点分别用 `L = T(−1, 0, 0)` 和 `R = T(1, 0, 0)`。样例中顶点的 z 都是 0，先只算 x 和 y。

```text
右边  P × R × p  →  (0.5 × (x + 1),  0.5 × y + 0.15)
左边  P × L × p  →  (0.5 × (x − 1),  0.5 × y + 0.15)
```

| 局部点 | 右移 1 后 | 父节点缩放后 | 再上移 0.15 | 同一个点在左实例 |
|---|---|---|---|---|
| 局部原点 `(0,0)` | (1, 0) | (0.5, 0) | **(0.5, 0.15)** | **(−0.5, 0.15)** |
| 顶点 0 `(−0.7,−0.6)` | (0.3, −0.6) | (0.15, −0.3) | (0.15, −0.15) | (−0.85, −0.15) |
| 顶点 1 `(0.7,−0.6)` | (1.7, −0.6) | (0.85, −0.3) | (0.85, −0.15) | (−0.15, −0.15) |
| 顶点 2 `(0,0.6)` | (1, 0.6) | (0.5, 0.3) | (0.5, 0.45) | (−0.5, 0.45) |

```text
 y
 0.45            /\                         /\
                /  \                       /  \
 0.15          / •  \                     / •  \      • 局部原点变换后的位置
              /      \                   /      \
−0.15        /________\                 /________\
          −0.85      −0.15      0      0.15      0.85     x
```

**反过来算一次。** 写成 `R × P` 后，原点先在父节点中变成 `(0,0.15)`，最后才向右移 1，结果为 `(1,0.15)`。子节点的位移绕过了父节点的缩放。若例子里只有平移，调换顺序可能恰好看不出错误。这就是用带缩放的父节点做测试的好处。

### 4.3　调试器里为什么要看矩阵的 [3]？

把右实例的矩阵按数学上的行排开。点写成 `(x,y,z,1)`，最后的 1 让平移列参与计算。

```text
           P × R                   原点          结果
 [ 0.5   0     0     0.5  ]        [ 0 ]       [ 0.5  ]
 [ 0     0.5   0     0.15 ]    ×   [ 0 ]   =   [ 0.15 ]
 [ 0     0     0.5   0    ]        [ 0 ]       [ 0    ]
 [ 0     0     0     1    ]        [ 1 ]       [ 1    ]
```

GLM 的 `M[col][row]` 先选列，因此 `M[3]` 正是右边那一列。[toGlm](../src/gl_model_loader.cpp#L30) 依次把 Assimp 的 `a1,b1,c1,d1` 送入第一列，最后把 `a4,b4,c4,d4` 送入第四列。目标是让同一个点在两套表示中得到同一个结果。若误按行填入 GLM 构造函数，平移就可能跑到最后一行。

**法线为什么另算？** 平移不会改变方向。非均匀缩放还会改变垂直关系。例如切线 `(1,1)` 与法线 `(1,−1)` 点积为 0。若 x 放大两倍，两者都照位置的规则缩放，点积变成 `2×2 − 1 = 3`。用逆转置把法线变成 `(0.5,−1)`，又有 `2×0.5 − 1 = 0`。这解释了[顶点着色器的 Normal](../shader/0.test_min/1.cast_spot_light.vs#L17)。有缩放轴为零时矩阵不可逆，当前 shader 需要避开这种输入。

### 4.4　为什么共用一份几何，还要算两次包围盒？

[更新范围的循环](../src/gl_model_loader.cpp#L187) 在 `if (firstMesh)` 外面。把上表中六个模型空间顶点按分量取最小和最大，就能复原 [center() 和 radius()](../include/gl_model.hpp#L53)。

```text
min    = (−0.85, −0.15, 0)       max = (0.85, 0.45, 0)
center = (min + max) / 2             = (0, 0.15, 0)
radius = length(max − min) / 2       = √(0.85² + 0.30²) ≈ 0.901388
```

这里取轴对齐包围盒的半对角线作半径，便于快速把模型放进视野。如果只在首次上传时更新范围，中心就落到左边的 `(−0.5,0.15,0)`。右三角形虽然仍会绘制，自动取景却已经偏了。

- [演示程序](../src/model_demo.cpp#L63) 用 `world = S(1/radius) × T(−center)`，先把中心搬到原点，再统一缩放。右侧原点变成约 `(0.555,0,0)`，之后还有相机和投影。
- [像素测试](../tests/model_tests.cpp#L45) 让 `world`、`view`、`projection` 都是单位矩阵。这时 `x = −0.5, 0, 0.5` 对应窗口横向的 1/4、1/2、3/4。看 `y = 0` 那条扫描线，预期是**亮、暗、亮**。这同时检查了两边确实画出来，且中间留有间隙。

<a id="walk"></a>

## 5　源码跟读 · 用六个断点走完一帧

把 [model_demo.cpp](../src/model_demo.cpp#L58)、[gl_model_loader.cpp](../src/gl_model_loader.cpp#L153) 和 [gl_model.hpp](../include/gl_model.hpp#L37) 并排打开。第一遍先跳过纹理解码细节，只跟踪同一个 `id`。链接指向当前行，源码改动后可按函数名或表中的语句搜索。

<a id="run"></a>

### 5.1　调试准备

项目的 [CMake 预设](../CMakePresets.json) 使用 VS 2022 和 `C:/dev/vcpkg`。已有配置可直接构建。以下命令在仓库根目录的 PowerShell 中执行。若本机工具链路径不同，请沿用本机已配置的构建目录或在配置时指定实际的 `CMAKE_TOOLCHAIN_FILE`。

```powershell
# 首次配置或需要开启测试时执行
cmake --preset windows-msvc -DBUILD_TESTING=ON
cmake --build --preset windows-msvc-debug --target ModelDemo ModelTests

$build = ".\out\build\windows-msvc"
$demo = Join-Path $build "Debug\ModelDemo.exe"
& $demo .\model\instances.gltf
ctest --test-dir $build -C Debug -R '^model_import_and_draw$' --output-on-failure
```

在 IDE 里选 `ModelDemo`，把命令行参数设为 `instances.gltf` 的完整路径，或者把工作目录设成仓库根目录再传 `model/instances.gltf`。直接不传参数会加载风车。只运行终端命令也能看到模型计数，按 Esc 退出。

<details>
<summary>本机没有 C:/dev/vcpkg，怎样复用已经装好的依赖？</summary>

这次验证使用 VS 2026、用户目录下的 vcpkg 和原构建目录中已经安装好的 x64 依赖。若这些路径和版本与你的一致，可用下面的命令单独构建，不需要改预设。这里关闭了自动安装，依赖不齐时请先按项目配置安装。

```powershell
$build = ".\out\model-reading-verify"
$deps = (Resolve-Path ".\out\build\windows-msvc\vcpkg_installed").Path
cmake -S . -B $build -G "Visual Studio 18 2026" -A x64 `
  "-DCMAKE_TOOLCHAIN_FILE=$env:USERPROFILE/dev/vcpkg/scripts/buildsystems/vcpkg.cmake" `
  "-DVCPKG_INSTALLED_DIR=$deps" -DVCPKG_MANIFEST_INSTALL=OFF `
  -DVCPKG_TARGET_TRIPLET=x64-windows -DBUILD_TESTING=ON
cmake --build $build --config Debug --target ModelTests ModelDemo -- /m:1 /nr:false
ctest --test-dir $build -C Debug -R '^model_import_and_draw$' --output-on-failure
& (Join-Path $build "Debug\ModelDemo.exe") .\model\instances.gltf
```

</details>

| 实测输入 | `meshes` | `instances` | `materials` | `textures` | 每次 `Model::draw` 的几何提交次数 |
|---|---:|---:|---:|---:|---:|
| `model/quad.obj` | 1 | 1 | 1 | 2 | 1 |
| `model/instances.gltf` | 1 | 2 | 1 | 2 | 2 |
| `model/windmill/windmill.obj` | 15 | 15 | 15 | 16 | 15 |

前四列是当前样例的加载结果，末列由绘制循环推得。调试中若数字对不上，先核对文件名。[CMake 的同步目标](../CMakeLists.txt#L53) 在构建时把资源复制到输出目录。测试和默认模型使用那份副本，显式传入路径时读的是传入的文件。

<a id="breakpoints"></a>

### 5.2　把断点按执行顺序排好

下面按 `instances.gltf` 单次加载、只观察第一帧来数。断点停下时本行一般尚未执行，想看插入后的结果要单步越过这一行。

| 顺序 | 停在哪里 | 看什么 | 预期 |
|---|---|---|---|
| 1 | [ReadFile 后](../src/gl_model_loader.cpp#L159) | `scene->mNumMeshes`、根节点的 `mNumChildren` | 1 份网格、2 个孩子 |
| 2 | [visit 计算 transform](../src/gl_model_loader.cpp#L170) | `node.mName`、`parent`、执行后的 `transform[3]` | 依次是 parent、left、right。后两个 x 为 −0.5、0.5 |
| 3 | [if (firstMesh)](../src/gl_model_loader.cpp#L177) | `id`、`firstMesh`、`part->second` | 左边 `0, true, 0`，右边 `0, false, 0` |
| 4 | [uploadMesh 返回前](../src/gl_model_loader.cpp#L63) | `vertices.size()`、`indices.size()` | 3 和 3，只停一次 |
| 5 | [追加实例](../src/gl_model_loader.cpp#L184) | 越过本行再看 `model.instances_` 和 `model.meshes_` | 实例从 1 增至 2，几何始终为 1 |
| 6 | [提交绘制之前](../include/gl_model.hpp#L45) | `instance.meshIndex`、`instance.nodeToModel[3]`、`part.geometry` | 两次使用同一几何，平移列不同 |

实际断点顺序为 `1 → 2(父) → 2(左) → 3 → 4 → 5 → 2(右) → 3 → 5 → 6 → 6`。第二帧只重复最后两次。**若在 4 停了两次，先查几何复用。若只在 5 停了一次，先查节点遍历和分支位置。**

### 5.3　第一次单步时最容易跳丢的三处

**第一处，走到 `auto visit = …` 却跳过了整个函数体。** 这一行定义了一个可调用对象。程序到 [visit(visit, …)](../src/gl_model_loader.cpp#L197) 才真正从根节点开始，想进入函数体就在这里单步进入。`[&]` 让它使用外层的 `model`、`scene` 和缓存。`self` 接收这个可调用对象本身，于是 [self(self, child, transform)](../src/gl_model_loader.cpp#L195) 可以继续向下递归。

```text
visit(parent, I)                  当前没有网格，继续处理孩子
  visit(left, P)                  第一次遇到网格 0，建材质、上传、记实例、算范围
  返回父节点，进入下一个孩子
  visit(right, P)                 复用网格 0，记实例、算范围
返回 load，检查范围并交出 Model
```

**第二处，一行代码同时完成了查找和登记。**

```cpp
auto [part, firstMesh] = meshIndices.try_emplace(id, model.meshes_.size());
```

把它换成下面的思路理解。两段代码在本例里得到相同结果，展开版方便下断点。

```cpp
auto part = meshIndices.find(id);
const bool firstMesh = (part == meshIndices.end());
if (firstMesh) {
    const auto newIndex = model.meshes_.size();
    part = meshIndices.emplace(id, newIndex).first;
}
```

`part` 是映射表的迭代器。`part->first` 是 Assimp 编号，`part->second` 是模型下标。第一次登记时，当前长度恰好是即将追加的位置。第二次遇到网格 0 时，长度已经是 1，`try_emplace` 保留先前的 0。材质映射做同样的事，但只有第一次遇到某份几何时才需要查询它。

**第三处，`uploadMesh` 已经返回，为什么还能画？** [构造 Mesh](../src/gl_model_loader.cpp#L63) 时，临时数组里的字节已通过 `glBufferData` 交给 OpenGL。`load` 结束后 `Importer` 释放场景，`Model` 留下自己的矩阵、下标和 GL 资源包装对象。整个过程中没有把 `aiMesh*` 塞进 `Model`。

要读资源生命周期，只追一条线就够了。[Window 初始化](../src/window.cpp#L41) 让上下文在当前线程生效，随后才允许加载器创建 GL 资源。[Model 禁止复制、允许移动](../include/gl_model.hpp#L31)，底层 [GLObject 移动时](../include/gl_object.hpp#L62) 把原句柄清零。离开作用域时，模型先于窗口销毁，因而能在上下文仍有效时释放 GL 资源。

### 5.4　从返回的 Model 再走一遍绘制

加载结束后跳到 [main 的渲染循环](../src/model_demo.cpp#L84)。调用方预先执行了 `program.use()` 并设置灯光，每帧更新视图和投影。然后逐行读 [Model::draw](../include/gl_model.hpp#L37)。

| 每次循环的语句 | 第一次 | 第二次 |
|---|---|---|
| `meshes_[instance.meshIndex]` | 取几何 0 | 仍取几何 0 |
| `materials_[part.materialIndex]` | 取材质 0 | 仍取材质 0 |
| `setMat4("model", …)` | `world × 左矩阵` | `world × 右矩阵` |
| `setMaterial` 和两次 `bind` | 把两张纹理接到单元 0、1 | 重新设置同一套绑定 |
| `part.geometry.draw()` | 读三个索引画左边 | 读同一组三个索引画右边 |

回头再看开篇的问题。下一帧需要的几何字节和图像由 GL 对象保留，怎么找它们由 `Model` 的表记录，绘制时变化的矩阵由调用方和实例共同给出。此时已经可以关掉整个 Assimp 源码窗口了。

<a id="textures"></a>

## 6　工程跟读 · 风车的门廊和旗帜共用什么？

在 [Awning](../model/windmill/windmill.mtl#L41) 和 [Banner](../model/windmill/windmill.mtl#L72) 下面，`map_Kd` 都指向 `../../texture/checker.ppm`。它们的 `Ns` 分别是 12 和 64。试着预测一下，哪几个下标会相等？

| 部件 | Assimp 材质编号 | `materials_` 下标 | `diffuseIndex` | `specularIndex` | `shininess` |
|---|---:|---:|---:|---:|---:|
| Awning | 9 | 8 | **10** | **1** | 12 |
| Banner | 15 | 14 | **10** | **1** | 64 |

表中的数值取自当前样例和遍历顺序。可以改变的是编号，应该保住的是共享关系。两者都从 `textures_[10]` 取棋盘图，绘制时都把它放到单元 0。两者的 `Ks` 也相同，因而连纯色镜面纹理都共用。高光指数仍能各自变化。

### 6.1　一个缓存为什么不够？

| 在哪里查 | 用什么查 | 命中后少做什么 |
|---|---|---|
| [meshIndices](../src/gl_model_loader.cpp#L176) | 当前场景的网格编号 | 免去重复转换顶点和创建几何，仍追加实例 |
| [materialIndices](../src/gl_model_loader.cpp#L179) | 当前场景的材质编号 | 免去重复解析同一材质，仍可被不同几何选用 |
| [TextureCache::files](../src/gl_model_loader.cpp#L124) | 整理后的外部路径或带 `embedded:` 前缀的名称 | 免去再次解码和上传同一张图 |
| [TextureCache::colors](../src/gl_model_loader.cpp#L109) | 钳制到 0～1、量化后的四个 RGBA 字节 | 免去重复创建同色的 1×1 纹理 |

只检查材质编号时，9 和 15 会各读一次图。只检查图像路径并合并整份材质时，12 和 64 又只能保留一个。把“材质相同”和“用到同一张图”分开判断，才能同时满足共享和独立调整。

这些映射随 `load` 结束而销毁。第二次调用 `load` 会重新建表。要跨模型共享，需另行决定资源由谁持有、何时释放，尤其不能把两个文件的 `embedded:*0` 当成同一张图片。

### 6.2　跟进 resolve 的三条路径

从 [TextureCache::read](../src/gl_model_loader.cpp#L139) 进入。它先取漫反射色、镜面色、高光指数，缺省或无效的高光指数用 32，再分别为漫反射和镜面调用 `resolve`。`GetTexture(type, 0, …)` 的 0 表示取这一类型的第一张图。

1. **没有贴图引用。** [solid](../src/gl_model_loader.cpp#L104) 把颜色转成一个像素。例如 `Ks = (0.04,0.04,0.04)`，按 `0.04 × 255 + 0.5` 再取整，得到 `(10,10,10,255)`。
2. **有外部文件。** [resolve](../src/gl_model_loader.cpp#L119) 统一斜杠，以模型文件所在目录拼接相对路径并整理 `..`。查不到缓存才调用 `fromFile`。对这个项目的 OBJ，在导入时已翻转 UV，解码时关闭纵向翻转。若材质库和模型分居不同目录，要特别检查最终的 `key`。
3. **图像嵌在模型内。** [embeddedTexture](../src/gl_model_loader.cpp#L73) 在 `mHeight == 0` 时把 `mWidth` 当压缩数据的字节数，交给 `stbi_load_from_memory`。高度非零时逐个读取像素的 `r,g,b,a` 字段并重排为 RGBA。

若有引用但图像加载失败，代码会报告路径并回到颜色。成功读取图片后，当前 shader 直接采样图片，材质颜色只用于回退。想同时保留贴图和染色，可以接着读[贴图调色实验](opengl_model_loading.md#tint)。

> **用数字验算**　风车里有 13 种纯色漫反射、2 种纯色镜面反射和 1 张棋盘图，共 16 张纹理。只有棋盘图宽度大于 1。[测试](../tests/model_tests.cpp#L74) 会检查宽度大于 1 的纹理只有一张，且至少两种材质在用它。这里用宽度辨认图片只适用于这份已知样例。

<a id="change"></a>

## 7　动手改两处 · 每次先写出预期

### 7.1　只改数据，给模型再加一个三角形

用 [instances.gltf](../model/instances.gltf) 的副本做实验。这个样例把顶点字节嵌在文件中，所以副本可以单独放在其他目录。把副本中的整个 `nodes` 数组替换为下面的内容，保留其他字段。

```json
[
  { "name": "parent", "translation": [0, 0.15, 0], "scale": [0.5, 0.5, 0.5], "children": [1, 2, 3] },
  { "name": "left",  "mesh": 0, "translation": [-1, 0, 0] },
  { "name": "right", "mesh": 0, "translation": [1, 0, 0] },
  { "name": "top",   "mesh": 0, "translation": [0, 1.4, 0] }
]
```

把新文件路径传给 `ModelDemo`。先在纸上写下 `uploadMesh` 和 `instances_.push_back` 各执行几次，顶端三角形的原点和整个包围盒的中心分别在哪里，再看答案。

<details>
<summary>展开核对第三个实例的实测结果</summary>

一份几何、三个实例、一份材质、两张纹理。`uploadMesh` 一次，追加实例三次，每帧提交三次。新原点为 `(0, 1.4 × 0.5 + 0.15, 0) = (0,0.85,0)`。顶点最高到 1.15，最低仍为 −0.15，全体中心变为 `(0,0.5,0)`，半径约为 1.070047。演示程序会重新取景，所以旧的两个三角形在屏幕上也会显得小一些。

只给 `nodes` 追加条目却忘记更新父节点的 `children`，新节点就不在这条根节点遍历路径里。

</details>

<a id="override"></a>

### 7.2　改代码，只把左实例变红

回到原始双实例文件。这次保持几何共享，右边沿用默认材质，左边选择另一种材质。先问自己，修改 `materials_[0]` 会怎样？两边最终都查到它。修改 `meshes_[0].materialIndex` 也一样。**两次绘制能做出不同选择的位置，是实例记录。**

下面是可在练习副本中尝试的改法。原项目保持原样。这里先用节点名指定目标，实际应用可以把选择规则交给场景代码。

**第一步**　在 [gl_model.hpp](../include/gl_model.hpp#L24) 引入 `#include <optional>`，在 `MeshInstance` 末尾追加一个默认留空的材质下标。原有两个字段的聚合初始化仍然可用。

```cpp
struct MeshInstance {
    std::size_t meshIndex;
    glm::mat4 nodeToModel;
    std::optional<std::size_t> materialOverride{};
};
```

**第二步**　在 [追加实例](../src/gl_model_loader.cpp#L184) 的下一行，为名叫 `left` 的节点复制一份轻量的材质记录。原材质的高光参数和镜面贴图下标可以继续用，只换漫反射纹理。

```cpp
// 仅用于双实例样例，把这一段放在 instances_.push_back 之后
if (std::string(node.mName.C_Str()) == "left") {
    const auto base = model.meshes_.at(part->second).materialIndex;
    auto red = model.materials_.at(base);
    red.diffuseIndex = cache.solid(aiColor3D{1, 0, 0});
    model.materials_.push_back(red);
    model.instances_.back().materialOverride = model.materials_.size() - 1;
}
```

这里的 `auto red` 特意按值复制。若写成 `auto& red`，修改就会落到共享记录上，后续 `push_back` 还可能因扩容使引用失效。`ModelMaterial` 只含下标和参数，复制它不会复制 GL 纹理。

**第三步**　在 [draw 中选材质的那一行](../include/gl_model.hpp#L40) 改为下面两行。`value_or` 在覆盖值为空时返回原来的材质下标，所以其他实例沿用旧行为。

```cpp
const auto chosen = instance.materialOverride.value_or(part.materialIndex);
const auto& material = materials_.at(chosen);
```

**第四步**　在 [两个三角形的亮度检查后](../tests/model_tests.cpp#L57) 添加颜色检查。原测试只读红通道，白色、红色都会通过。要验证左右不同，还得读绿色和蓝色。这里仍然使用测试中的单位矩阵和白色环境光。

```cpp
unsigned char left[4]{}, right[4]{};
glReadPixels(w/4, h/2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, left);
glReadPixels(3*w/4, h/2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, right);
std::printf("left = (%d,%d,%d), right = (%d,%d,%d)\n",
            left[0], left[1], left[2], right[0], right[1], right[2]);
require(left[0] > 200 && left[1] < 20 && left[2] < 20, "Left should be red");
require(right[1] > 64 && right[2] > 64, "Right lost its original color");
require(model.materials().size() == 2 && model.textures().size() == 3, "Wrong resource counts");
```

这份改动在独立副本中读回的左侧 RGB 为 `(255,0,0)`，右侧为 `(255,255,255)`。几何仍有 1 份，实例仍有 2 个，材质和纹理分别增至 2 和 3。示例中的演示窗口开启了多盏灯，画面颜色会受光照影响。

**下一次扩展**　若一百个实例都需要同一种红色，上述循环会创建一百条材质记录。可以按“原材质下标和目标颜色”缓存覆盖材质。只按颜色缓存可能把高光指数不同的两种材质误合并。

### 7.3　遇到故障时从哪一层查起？

| 现象 | 先看哪里 | 一个有区分力的检查 |
|---|---|---|
| 读文件就失败 | [场景检查](../src/gl_model_loader.cpp#L159) | 观察实际 `path` 和 `importer.GetErrorString()`，确认读的是哪份文件 |
| 模型为空 | [遍历入口](../src/gl_model_loader.cpp#L197) | 无网格的父节点是否仍访问孩子？图元类型过滤后还有三角形吗？ |
| 两个三角形只看到一个 | `instances_.size()`，再看两次 `nodeToModel[3]` | 只有一条记录就查追加位置，有两条却重合就查矩阵和 uniform |
| 位置正确，取景却偏向一边 | [包围盒更新](../src/gl_model_loader.cpp#L187) | 是否漏掉缓存命中的实例？是否把局部点先变到了模型空间？ |
| 顶点像被拉散 | [属性布局](../src/gl_model_loader.cpp#L63) 和 [索引计数](../include/gl_mesh.hpp#L100) | 用第 1 节的字节公式复核，再确认绘制数量是 6 |
| 图片上下颠倒 | [UV 测试](../tests/model_tests.cpp#L68) | 用渐变图观察左上偏蓝、左下偏红，检查 UV 和解码是否都翻了一次 |
| 图片有了，材质却不对 | [材质绑定](../include/gl_model.hpp#L42) | 分别记下纹理表下标、GL 对象名和 sampler 单元号，检查是否混用 |
| 在工作线程加载时创建 GL 对象失败 | [加载接口的前提](../include/gl_model_loader.hpp#L8) | 当前线程有可用上下文吗？若要异步，可先解析为自有 CPU 数据，再交给渲染线程上传 |

<a id="rebuild"></a>

## 8　合上源码，自己搭一套加载器

第一轮可以沿用项目已有的 `Window`、`Program`、`Mesh`、`Texture2D` 和光照 shader。自己实现模型的数据结构、导入、遍历、资源复用和绘制。练习时把 [测试文件](../tests/model_tests.cpp) 当成调用方，先看它要求什么，再决定内部字段。若在独立分支中沿用公共接口，可以直接跑同一套测试。

### 8.1　每一步都留下一个看得见的结果

| 阶段 | 暂时只解决这一件事 | 做到什么可以继续 |
|---|---|---|
| ① 读文件 | 保持 `Importer` 存活，读 `quad.obj`，用导入选项并处理错误 | 打印 4 个顶点、2 个三角面。文件缺失时报告原因 |
| ② 上传一份几何 | 把位置、法线、UV 拼成 `Vertex`，展平面索引，配置三个属性 | `vertexCount() == 4`、`indexCount() == 6`。先用固定颜色程序或已绑定的测试材质观察四边形 |
| ③ 保留层级效果 | 递归传递父矩阵，先让每次出现都产生实例 | 用 `instances.gltf` 打印出两个原点，x 为 ±0.5 |
| ④ 分离几何和实例 | 引入旧网格编号到新下标的映射，按实例绘制 | 上传一次、提交两次，横向读回亮、暗、亮 |
| ⑤ 解析材质 | 先支持 1×1 颜色，再加外部图、内嵌图和失败回退 | 四边形两张图的宽度分别为 4、8，UV 方向正确 |
| ⑥ 复用资源 | 独立管理材质映射、图片缓存和颜色缓存 | 风车有 15 份几何、15 个实例。只有一张宽度大于 1 的纹理，被两种材质使用 |
| ⑦ 自动取景和清理 | 计算所有实例的包围盒，检查空几何和无效半径，保证资源在上下文消失前释放 | 双实例中心 `(0,0.15,0)`，切换风车仍能看全，测试结束时无 GL 错误 |

先写第 ① 步再看下面的提示。如果写到一半卡住，只展开自己需要的部分。

<details>
<summary>提示一 · 遍历的骨架怎样写？</summary>

```text
访问(节点, 父到模型)
    当前到模型 = 父到模型 × 节点局部变换
    对节点引用的每个源网格编号
        取出源网格，跳过不支持的图元
        如果第一次遇到这份几何
            查找或创建材质，必要时解析纹理
            上传几何并登记它在模型中的下标
        追加实例(几何下标, 当前到模型)
        用变换过的每个顶点扩展模型范围
    对每个子节点
        访问(子节点, 当前到模型)
```

只把“第一次需要做”的事放进判断里。每个实例都有自己的位置，即使几何已经见过，仍要贡献一次绘制记录和一次范围更新。

</details>

<details>
<summary>提示二 · 哪些边界条件最容易漏？</summary>

- `ReadFile` 可能失败，根节点可能缺失。场景不完整时让调用方知道哪个文件出了问题。
- 有效场景也可能没有可画的三角形。检查位置、法线和面是否可用，确保每面三个索引，每个索引小于顶点数。
- 初始化范围时让最小值从很大的正值开始，最大值从很小的负值开始。用零初始化会让远离原点的模型无故把原点算进包围盒。
- 所有实例处理完后拒绝空实例表、非有限半径和非正半径，避免自动取景时除以零。
- 离开 `load` 前检查有没有保留借用的 Assimp 指针，离开窗口作用域前检查是否还持有 GL 对象。

</details>

### 8.2　想再往前走，先判断现有设计的代价

| 需求 | 当前实现的代价或限制 | 可以尝试的方案与验证方法 |
|---|---|---|
| 同一棵树出现一万次 | 几何已共享，仍要发出一万次绘制 | 按几何和材质分组，提供每实例矩阵并用实例化绘制。比较提交次数与 CPU 帧时间 |
| 顶点很多、实例也很多 | 每个实例都遍历全部顶点来更新范围 | 为每份几何先算局部包围盒，再变换八个角。一般会得到更宽松的范围，可检查是否仍包住全部原始顶点 |
| 让一组子节点一起运动 | 当前只保留累积矩阵，原始父子关系和节点名已丢失 | 保留局部变换和父节点下标，修改父节点后重算后代。模型文件本身也要有可独立控制的部件 |
| 后台导入大模型 | 文件解析与 GL 上传在同一个函数中 | 分成 CPU 数据和上传两个阶段，明确顶点、索引及像素的所有权。先验证解析阶段可以脱离窗口运行 |

**最后一次自测**　如果还剩一张白纸，画出两个子节点、一个三角形、一份材质和两张纹理。标出哪里使用 Assimp 编号，哪里开始使用模型下标，哪里才出现 GL 纹理单元。然后回答“再添一个子节点，哪些容器变大，哪些函数多执行一次”。能解释这个变化，就可以尝试独立写出第 ③、④ 步。

<a id="lookup"></a>

## 末页 · 下标、单位和生命周期

| 看到的量 | 它索引什么或使用什么单位 | 何时还有效 |
|---|---|---|
| `node.mMeshes[i]` | `scene->mMeshes` 的编号 | 本次导入的场景内 |
| `mesh.mMaterialIndex` | `scene->mMaterials` 的编号 | 本次导入的场景内 |
| `face.mIndices[j]` | 当前网格内的顶点编号 | 导入后复制为 EBO 中的整数 |
| `meshIndex / materialIndex` | 当前模型的几何表、材质表 | 对应记录未被删除或重排时 |
| `diffuseIndex / specularIndex` | 当前模型的纹理表 | 对应记录未被删除或重排时 |
| `handle()` | GL 对象名 | 相应 GL 对象可用时 |
| `diffuseUnit / specularUnit` | 采样器读取的单元号，这里为 0、1 | 每次提交时要保证该单元绑定了预期对象 |
| `stride / offset / vertexBytes` | 字节 | 描述当前顶点布局或上传区间 |
| `indexCount` | 索引个数 | 传给 `glDrawElements` |
| `nodeToModel / world` | 局部到模型、模型到世界的矩阵 | 前者随实例保留，后者由调用方每次传入 |

回到 [加载入口](../src/model_demo.cpp#L58) · [节点遍历](../src/gl_model_loader.cpp#L169) · [每帧绘制](../include/gl_model.hpp#L37) · [验证用例](../tests/model_tests.cpp#L31) · [原有实验与 LearnOpenGL 对照](opengl_model_loading.md#comparison)
