# 多光源渲染：如何告诉 GPU 有几盏灯

在本项目的 OpenGL 3.3 练习中，建议给每类灯声明一个固定容量的 uniform 数组，再传一个整数表示当前有效数量。**有几盏就传几盏，没有就传 0。** 如果手电筒永远只有一支，也可以用单个 `SpotLight` 和一个 `bool` 开关。

先看一个容易出错的场景。上一帧有 4 盏点光源，这一帧关掉了中间两盏。

| 时刻 | CPU 要使用的灯 | GPU 数组各槽位 | 传给 GPU 的数量 | Shader 读取 |
|---|---|---|---:|---|
| 上一帧 | A、B、C、D | A、B、C、D | 4 | A、B、C、D |
| 这一帧 | A、D | A、D、C、D | 2 | A、D |
| 全部关闭 | 无 | A、D、C、D | 0 | 无 |

第二帧需要把 D 写到下标 1。只改数量会错误地读到 A、B。第三帧可以保留数组里的旧值，但必须把数量更新为 0。普通 uniform 的值会保留在对应的程序对象中，跳过整次上传会让上一帧的灯继续生效。

## 先从一次绘制看 CPU 和 GPU 各自做什么

打开 [main.cpp 的渲染循环](../src/main.cpp#L194-L224)，跟踪两个名字相似的变量。`light.position` 每帧都在变，`spotlight.position` 跟着相机走。为什么只能看到手电筒照亮箱子？

```text
CPU 更新 light.position
    └─ lamp.position → lightCubeProgram → 画一个白色小立方体

CPU 更新 spotlight.position、direction
    └─ setLight(lightingProgram, "light", spotlight)
        └─ lightingProgram → 计算箱子表面的颜色
```

这里的 `"light"` 是 GLSL 变量名。决定上传哪盏灯的是第三个参数 `spotlight`。绘制白色立方体只改变了屏幕上对应像素的颜色，箱子的着色器不会自动发现旁边有个发亮的模型。

加入多光源后，白色立方体仍然可以独立绘制。真正新增的是从 `light` 到 `lightingProgram` 的一条数据路径。

```text
CPU 维护场景              OpenGL 程序中的 uniform          每个片段执行
points = [A, D]  ──────→ pointLights[0] = A  ─────┐
                         pointLights[1] = D  ─────┤
points.size()    ──────→ pointLightCount = 2 ─────┴→ 计算 A、D 的贡献并相加
```

### 三个容易混淆的数量

| 问题 | 例子 | 由谁决定 |
|---|---:|---|
| 数组能装几盏灯？ | 4 | GLSL 数组声明 |
| 本次绘制用几盏灯？ | 2 | CPU 传入的 `pointLightCount` |
| 一次 OpenGL 调用写几个值？ | 1 | 调用 `glUniform*` 时指定的元素个数 |

看一下 [Program 的 setter](../include/gl_program.hpp#L141-L149)。`setInt("pointLightCount", 2)` 最终调用 `glUniform1i(location, 2)`，写入一个值为 2 的整数。`glUniform3fv(location, 1, data)` 中的 1 表示写入一个 `vec3`。即使连续上传了两次灯的位置，OpenGL 也不会替你更新第一个整数。

### 什么时候用开关，什么时候用数组？

如果需求只是“太阳可以消失，手电筒可以关闭，点光源数量可变”，可以先保留教程中的单个平行光和聚光灯。下面是一个独立选项，与后文的全数组版二选一。

```glsl
// 全局声明，保留教程的 dirLight 和 spotLight
uniform bool hasDirLight;
uniform bool hasSpotLight;
uniform int pointLightCount;

// 在 main() 中，已经算出 norm 和 viewDir
vec3 result = vec3(0.0);
if (hasDirLight)
    result += CalcDirLight(dirLight, norm, viewDir);
for (int i = 0; i < pointLightCount; ++i)
    result += CalcPointLight(pointLights[i], norm, FragPos, viewDir);
if (hasSpotLight)
    result += CalcSpotLight(spotLight, norm, FragPos, viewDir);
```

```cpp
// 假设 sunEnabled、flashlightOn 是输入系统维护的两个 bool
lightingProgram.use();
lightingProgram.setInt("hasDirLight", sunEnabled);
lightingProgram.setInt("hasSpotLight", flashlightOn);
if (sunEnabled)
    t::setLight(lightingProgram, "dirLight", sun);
if (flashlightOn)
    t::setLight(lightingProgram, "spotLight", spotlight);
// 点光源的数量和数据仍需单独上传，见第 1 节
```

如果未来可能同时出现车灯、探照灯和手电筒，聚光灯也用数组会更方便。只有一盏时，数量 0 和 1 已经能表达开关状态，无需再同步一个 `hasSpotLight`。


## 1. 从项目中的固定四盏灯改起

[教程片段着色器](../shader/2.lighting/6.multiple_lights/6.multiple_lights.fs#L45) 把 `NR_POINT_LIGHTS` 同时用作数组长度和循环上限，还无条件计算了一盏平行光和一盏聚光灯。把这两种职责分开就能动态开关光源。

- **容量**由 GLSL 编译时常量确定。GLSL 330 的普通 uniform 数组不能用运行时的 `uniform int` 声明长度。
- **有效数量**由 CPU 在绘制前设置，必须在 0 到容量之间。GPU 不会从 C++ 的 `vector` 或本次写入的字段数推断它。

### GLSL 端

保留教程原有的结构体、材质、输入输出、`viewPos` 和三个光照函数。用下面的声明替换旧的光源宏和光源 uniform，再替换 `main()`。容量取小值，方便做实验。

```glsl
uniform DirLight   dirLights[1];
uniform PointLight pointLights[4];
uniform SpotLight  spotLights[2];

uniform int dirLightCount;
uniform int pointLightCount;
uniform int spotLightCount;

void main()
{
    vec3 norm = normalize(Normal);
    vec3 viewDir = normalize(viewPos - FragPos);
    vec3 result = vec3(0.0);

    for (int i = 0; i < dirLightCount; ++i)
        result += CalcDirLight(dirLights[i], norm, viewDir);

    for (int i = 0; i < pointLightCount; ++i)
        result += CalcPointLight(pointLights[i], norm, FragPos, viewDir);

    for (int i = 0; i < spotLightCount; ++i)
        result += CalcSpotLight(spotLights[i], norm, FragPos, viewDir);

    FragColor = vec4(result, 1.0);
}
```

### 为什么从黑色开始累加？

教程原先用平行光的返回值初始化 `result`。取消平行光后，这个初值也要跟着改。对一个片段，假设两盏灯各自算出的线性 RGB 如下。

```text
初值                  (0.00, 0.00, 0.00)
暖色点光源           + (0.60, 0.20, 0.05)
冷色聚光灯           + (0.05, 0.10, 0.50)
                     -------------------
累加结果              (0.65, 0.30, 0.55)
```

关闭手电筒后只剩第一项。把亮度除以光源数量会导致添加一盏没有照到该片段的灯也让画面变暗，因此这里直接求和。

在[原始光照函数](../shader/2.lighting/6.multiple_lights/6.multiple_lights.fs#L85)中，每盏灯都返回自己的环境光、漫反射和镜面反射之和。点光源还要乘距离衰减，聚光灯再乘光锥强度。这带来两个很容易观察的现象。

- 增加许多灯时，环境光也会叠加。若希望整个场景有一份固定底色，可以把公共环境光移到循环外，同时移除各灯重复的环境项。
- 多个亮光相加可能超过 1。在普通归一化颜色缓冲中，高亮区域可能变成一片白色。调试时先降低单灯强度，用不同颜色区分贡献。


### C++ 端

[gl_lighting.hpp](../include/gl_lighting.hpp#L119) 已经为三种光源提供了 `setLight` 重载。传入前缀 `"pointLights[1]"`，它就会设置 `pointLights[1].position`、`pointLights[1].diffuse` 等字段。下面的辅助函数只负责数量和下标。

```cpp
#include "gl_lighting.hpp"
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace t = tutorial::gl;

struct SceneLights {
    std::vector<t::DirectionalLight> directional;
    std::vector<t::PointLight> points;
    std::vector<t::SpotLight> spots;
};

template<class Light>
void uploadLights(const t::Program& program, const std::string& arrayName,
                  const std::string& countName, const std::vector<Light>& lights,
                  std::size_t capacity)
{
    const auto count = std::min(lights.size(), capacity);
    program.setInt(countName, static_cast<int>(count));
    for (std::size_t i = 0; i < count; ++i) {
        t::setLight(program, arrayName + "[" + std::to_string(i) + "]", lights[i]);
    }
}

void uploadSceneLights(const t::Program& program, const SceneLights& scene)
{
    program.use();
    uploadLights(program, "dirLights",   "dirLightCount",   scene.directional, 1);
    uploadLights(program, "pointLights", "pointLightCount", scene.points,      4);
    uploadLights(program, "spotLights",  "spotLightCount",  scene.spots,       2);
}
```

当前 [main.cpp](../src/main.cpp#L136) 加载的是单聚光灯示例。试验时要让 `lightingProgram` 加载配套的多光源顶点着色器和修改后的片段着色器。更新灯的位置和方向后，用下面的代码替换[原来的单灯上传](../src/main.cpp#L205)，保留材质、相机和矩阵设置。

```cpp
SceneLights scene;
scene.points.push_back(light);         // 移动的点光源
scene.spots.push_back(spotlight);      // 注释此行即可关闭手电筒
uploadSceneLights(lightingProgram, scene);
```

示例每帧重新构造集合，便于观察变化。所有物体共用同一组灯时，在物体循环之外上传一次即可。若将集合移到循环外长期保存，记得更新其中的灯，避免每帧重复追加。

**容量超限时**，示例只取前几盏，上传数量和循环次数始终一致。实际项目可先按影响范围筛选再截断。扩容时同步修改两端，并检查程序链接结果，片段着色器的 uniform 空间也要供材质等其他参数使用。

### 按顺序接入当前项目

1. **切换着色器。** 为保留教程原版，可把 [6.multiple_lights.vs](../shader/2.lighting/6.multiple_lights/6.multiple_lights.vs) 和 [6.multiple_lights.fs](../shader/2.lighting/6.multiple_lights/6.multiple_lights.fs) 复制到 `shader/0.test_min/`，在副本里改上述代码，再更新程序路径。

   ```cpp
   const auto lightingProgram = t::Program::fromFiles(
       SHADER("0.test_min/6.multiple_lights.vs"),
       SHADER("0.test_min/6.multiple_lights.fs"));
   ```

2. **先只开一盏移动的点光源。** 保留材质纹理和 `viewPos`，只执行 `scene.points.push_back(light)`。教程顶点着色器把位置和法线变换到世界空间，灯的位置和相机位置也使用世界坐标。此时按原有的数字键切换点光源颜色，观察箱子表面。
3. **再打开手电筒。** 在更新 `spotlight.position` 和 `spotlight.direction` 后将它加入集合。`setLight` 会把 [SpotLight 的半角](../include/gl_lighting.hpp#L71-L86)转换后的余弦值传给 `cutOff` 和 `outerCutOff`。传入角度时使用 `setConeDegrees`，避免把度数直接与点积比较。
4. **最后加入平行光。** 在上传前执行 `scene.directional.push_back(t::DirectionalLight{});`，比较相机转身前后同一个箱子上的光照。平行光方向固定，手电筒跟随视线，移动点光源有自己的轨迹。

每次绘制时，建议按变化频率安排数据更新。

| 时间 | 更新数据 | 代码位置 |
|---|---|---|
| 程序链接后，材质首次使用时 | 纹理单元、材质高光指数 | 绑定对应程序后 |
| 每帧移动灯和相机后 | 公共灯表、相机位置、视图矩阵 | 箱子循环外 |
| 每个物体绘制前 | 模型矩阵，若按物体选灯还要更新灯列表 | 箱子循环内 |
| 切换到灯泡标记时 | 标记的矩阵 | 先绑定 `lightCubeProgram` |

如果同一帧的所有箱子都使用相同的灯，重复上传整张灯表没有收益。按当前封装，一盏点光源需要写位置、三种颜色和三个衰减系数，共 7 次 setter 调用。4 盏灯加一个数量就是 29 次。假设画 40 个箱子，放进物体循环会变成 1,160 次，而每个片段实际计算的光源数仍然是 4。


## 2. 三个开源项目如何选择光源

| 渲染路径 | 数量从哪里来 | 如何找到要计算的灯 |
|---|---|---|
| 本文示例 | CPU 传每类灯的有效数量 | 顺序读取数组前几项 |
| Godot 4.4 Compatibility | 按物体分别传点光源和聚光灯数量 | 用物体的索引数组查公共光源数据 |
| Unity URP Forward | 取每物体上限和关联数量中的较小值 | 主光单独处理，附加光共用索引访问流程 |
| Three.js r170 WebGL | 编译前把各类灯的数量写入 GLSL | 用对应程序变体遍历分类数组 |

### Godot：同一批灯，不同物体读取不同下标

Godot 把点光源称为 OmniLight。假设公共光源表里有 100 盏灯，箱子 A 只受第 0、3、9 号灯影响，箱子 B 只受第 3 号灯影响。两次绘制可以共用第 3 号灯的数据。

| 绘制对象 | `omni_light_count` | `omni_light_indices` 有效部分 |
|---|---:|---|
| 箱子 A | 3 | `[0, 3, 9]` |
| 箱子 B | 1 | `[3]` |
| 箱子 C | 0 | `[]` |

这也解决了开头关掉中间两盏灯的问题。保留公共表中的 A、B、C、D，传入索引 `[0, 3]` 和数量 2 即可。下列伪代码展示两次寻址的区别。

```glsl
for (uint i = 0u; i < omni_light_count; ++i) {
    uint lightIndex = omni_light_indices[i];
    result += CalcPointLight(pointLights[lightIndex], norm, FragPos, viewDir);
}
```

沿源码阅读时，先看 [C++ 上传实例的数量和索引](https://github.com/godotengine/godot/blob/4.4-stable/drivers/gles3/rasterizer_scene_gles3.cpp#L3093-L3101)，再看 [GLSL 声明](https://github.com/godotengine/godot/blob/4.4-stable/drivers/gles3/shaders/scene.glsl#L286-L296) 和 [片段阶段取索引计算光照](https://github.com/godotengine/godot/blob/4.4-stable/drivers/gles3/shaders/scene.glsl#L2004-L2035)。聚光灯有独立的数量和索引。

#### 把索引方案缩小到本项目的两个箱子

先手工指定两组索引，暂时不写空间筛选算法。假设公共表按 A、B、C、D 的顺序上传了四盏灯。保留 `pointLights[4]`，把第 1 节的点光源循环替换为下面的访问方式。示例采用有符号 `int`，可以直接复用项目的 `setInt`，Godot 原版用的是 `uint`。

```glsl
// 全局声明
uniform int pointLightIndices[4];
uniform int objectPointCount;

// main() 内替换原点光源循环，不要同时保留两个循环
for (int i = 0; i < objectPointCount; ++i) {
    int index = pointLightIndices[i];
    result += CalcPointLight(pointLights[index], norm, FragPos, viewDir);
}
```

```cpp
// 假设公共灯表已经上传，且 lightingProgram 仍处于绑定状态
// 第一个箱子使用 A、D
lightingProgram.setInt("objectPointCount", 2);
lightingProgram.setInt("pointLightIndices[0]", 0);
lightingProgram.setInt("pointLightIndices[1]", 3);
lightingProgram.setMat4("model", cubes[0].modelMatrix());
litCube.draw();

// 第二个箱子只使用 D
lightingProgram.setInt("objectPointCount", 1);
lightingProgram.setInt("pointLightIndices[0]", 3);
lightingProgram.setMat4("model", cubes[1].modelMatrix());
litCube.draw();
```

原来的 `pointLightCount` 如果不再参与着色，应一并去掉对应声明和上传。公共表的有效长度可以保留在 CPU 端，用于验证索引。这里有两个独立的边界条件。

- `objectPointCount` 不能超过物体索引数组容量。
- 每个索引必须落在当前公共表的有效范围内。若 CPU 对公共表重新排序或删除灯，关联索引也要同步更新。

当两个箱子都能正确显示 D 的颜色时，试着只修改公共表里 D 的颜色。两个箱子应当同时改变，无需改动任何索引。

#### CPU 如何选出可能影响箱子的灯？

可以先用球体近似箱子的范围。设箱子中心为 C、包围球半径为 r，点光源位置为 L、影响半径为 R。若两个球心的距离大于 R + r，两个球就不相交。

```cpp
const glm::vec3 delta = light.position - center;
const float reach = lightRadius + objectRadius;
const bool overlaps = glm::dot(delta, delta) <= reach * reach;
```

只比较灯到箱子中心的距离与 R，会漏掉位于光照边缘的大箱子。包围球允许少量多选，能保留可能受光的边角。这里是教学用筛选方法，Godot 的源码链接展示的是筛选结果如何交给 Shader。

本项目的距离衰减为 `1 / (constant + linear·d + quadratic·d²)`，在正常的正系数下不会自动降到零。引入有限的 R 是额外的近似。可以先约定可忽略的亮度阈值，在边界附近平滑衰减，避免灯进入列表时突然亮起。平行光没有位置，不能用这条球体相交规则排除。


### Unity URP：主光单独计算，附加光按物体限量

传统 Forward 路径中，`_AdditionalLightsCount.x` 表示每个物体的附加光上限，`unity_LightData.y` 表示物体关联的附加光数量。若上限为 8，物体关联了 12 盏附加光，Shader 就遍历 8 盏。这个数字不包括单独处理的主光。

点光源与聚光灯共用附加光的读取流程。Shader 根据索引读取位置、颜色、衰减和聚光方向等参数，再计算光照。这里的计数规则仅适用于传统 Forward，集群渲染分支有自己的遍历方式。

源码可对照 [C# 设置上限](https://github.com/Unity-Technologies/Graphics/blob/master/Packages/com.unity.render-pipelines.universal/Runtime/ForwardLights.cs#L810-L812)、[HLSL 计算数量](https://github.com/Unity-Technologies/Graphics/blob/master/Packages/com.unity.render-pipelines.universal/ShaderLibrary/RealtimeLights.hlsl#L245-L255) 和 [按索引读取附加光](https://github.com/Unity-Technologies/Graphics/blob/master/Packages/com.unity.render-pipelines.universal/ShaderLibrary/RealtimeLights.hlsl#L141-L178)。这些链接指向 Unity Graphics 的 `master` 分支，行号可能变化。

#### 沿着一个片段追踪 Unity 的读取过程

假设与物体关联的附加光索引为 `[5, 2, 8]`，上限为 2。以下是传统 Forward 访问流程的伪代码，省略阴影和光照层等细节。

```text
主光 → 单独计算一次
附加光数量 → min(2, 3) = 2
    i = 0 → 物体索引表[0] = 5 → 读取第 5 盏附加光
    i = 1 → 物体索引表[1] = 2 → 读取第 2 盏附加光
第 8 盏不进入本次循环
```

这里的 `min` 只决定循环次数。哪几盏灯排在列表前面，由生成列表的过程决定。可以对照 [GetPerObjectLightIndex 与 GetAdditionalLight](https://github.com/Unity-Technologies/Graphics/blob/master/Packages/com.unity.render-pipelines.universal/ShaderLibrary/RealtimeLights.hlsl#L185-L217)，观察局部下标如何映射到公共数据。

为什么能把点光源和聚光灯放在同一个循环里？回看教程的两个函数，方向、距离、漫反射和镜面高光有大量相同计算。可以先把不同灯转换成当前片段需要的公共数据。

```glsl
// 教学抽象，展示着色阶段需要的数据，不代表 Unity 的缓冲区布局
struct LightSample {
    vec3 directionToLight;
    vec3 color;
    float attenuation;
};
```

| 灯类型 | 片段指向光源的方向 | 衰减因子 |
|---|---|---|
| 平行光 | 光线传播方向取反并归一化 | 简化模型中取 1 |
| 点光源 | 从片段指向灯的位置 | 距离衰减 |
| 聚光灯 | 从片段指向灯的位置 | 距离衰减 × 光锥强度 |

有了统一的方向和衰减，就能复用 `max(dot(N, L), 0)` 等表面着色计算。若保留本项目的 Phong 材质，还需要分别保留环境光、漫反射和镜面反射颜色，不能把三种颜色直接压成一个 `color` 而期待结果完全一致。


### Three.js：编译前确定循环次数

WebGL 渲染器先[读取各类光源数组长度](https://github.com/mrdoob/three.js/blob/r170/src/renderers/webgl/WebGLPrograms.js#L290-L296)，再[替换 GLSL 中的数量标记](https://github.com/mrdoob/three.js/blob/r170/src/renderers/webgl/WebGLProgram.js#L225-L234)。例如点光源数量为 0 时，[预处理条件](https://github.com/mrdoob/three.js/blob/r170/src/renderers/shaders/ShaderChunk/lights_fragment_begin.glsl.js#L48-L85) 会排除对应的光照代码。

光源数量也参与[程序缓存键](https://github.com/mrdoob/three.js/blob/r170/src/renderers/webgl/WebGLPrograms.js#L414-L422)的生成。数量组合发生变化时，已有变体可以复用，遇到新组合则可能需要编译。只移动一盏灯、保持数量不变时，位置变化本身无需生成新变体。

#### 为什么这与 GLSL 不能动态声明数组长度并不矛盾？

下面的片段是输入给源码生成器的模板。程序在编译前把 `NUM_POINT_LIGHTS` 替换为十进制数字。

```glsl
#if NUM_POINT_LIGHTS > 0
    uniform PointLight pointLights[NUM_POINT_LIGHTS];
#endif

// main() 内
#if NUM_POINT_LIGHTS > 0
    for (int i = 0; i < NUM_POINT_LIGHTS; ++i)
        result += CalcPointLight(pointLights[i], norm, FragPos, viewDir);
#endif
```

有两盏灯时，编译器看到的是 `pointLights[2]` 和 `i < 2`。没有灯时，预处理器连数组声明一起移除，避免声明长度为 0 的数组。程序链接后，灯的位置和颜色仍然可以通过 uniform 更新。

| 操作 | 数量组合（点光源，聚光灯） | 在其他编译条件不变时 |
|---|---|---|
| 初始两盏点光源 | (2, 0) | 取得对应程序 |
| 移动其中一盏 | (2, 0) | 更新位置，沿用原程序 |
| 添加手电筒到参与渲染的灯列表 | (2, 1) | 查找另一变体，未命中时编译 |
| 再移除手电筒 | (2, 0) | 若原程序仍在缓存中，可以复用 |

仅把亮度设为 0，灯仍可能留在列表里，数量也不会随之改变。若点光源数量有 0 到 4 共五种取值，聚光灯有 0 到 2 共三种，就有 15 种可能组合。实际遇到多少组合取决于场景。对频繁增删灯的入门项目，运行时数量更容易调试。

### 同一个需求，三条数据路径

假设房间里有四盏点光源 A、B、C、D，玩家关掉 B 和 C，剩余两盏都照到当前箱子。

| 方法 | CPU 要做什么 | Shader 会看到什么 |
|---|---|---|
| 本文的连续数组 | 把 A、D 排到数组前面，设置数量 2 | 顺序读取下标 0、1 |
| 公共表加索引 | 若表中槽位保持不变，给箱子传 `[0, 3]` 和数量 2 | 先读两个索引，再取 A、D |
| 按数量生成变体 | 从参与渲染的列表中移除 B、C，选择两盏灯的变体 | 编译后的循环上限为 2 |

选择方案时先看变化发生在哪里。所有箱子总是共享几盏灯，连续数组就足够。不同房间里的箱子经常使用不同的灯，索引表更有价值。灯种类和数量组合较稳定时，可以再评估变体的编译与缓存成本。这些技术可以组合使用。


## 3. 用四个实验检查理解

| 操作 | 预期现象 |
|---|---|
| 只加入移动的 `light` | 箱子上的光照随点光源移动。单独隐藏灯泡模型，箱子仍然受光 |
| 再加入随相机移动的 `spotlight` | 手电筒光斑与点光源的贡献叠加 |
| 清空三类灯并重新上传 | 这个示例的箱子变黑，因为环境光也来自各盏灯。独立绘制的灯泡仍可能可见 |
| 加入 5 盏点光源，保持容量为 4 | 只有前 4 盏参与计算，移动第 5 盏不会改变箱子亮度 |

### 画面不符合预期时怎么查

| 现象 | 优先检查 |
|---|---|
| 改了多光源文件，仍然只有手电筒 | 检查 `Program::fromFiles` 的实际路径和构建目录里的 Shader 副本 |
| 灯泡在移动，箱子始终是黑的 | 确认 `pointLightCount` 为 1，检查 `pointLights[0].position` 和颜色字段是否写入正确程序 |
| 删掉最后一盏灯后仍然有光 | 检查空集合是否提前返回，确保先上传数量 0 |
| 关掉 B，消失的却是 D | 数量减少后，检查有效数据是否已移到数组前端，或索引是否已重建 |
| 第一个箱子正确，后面的箱子沿用它的光源 | 检查每次 draw 前是否更新了该物体的数量和索引，包括空列表 |
| 手电筒边缘异常或没有光斑 | 检查光轴方向、片段位置的坐标空间，以及内半角余弦是否大于外半角余弦 |

[Program::uniform](../include/gl_program.hpp#L104-L124) 会缓存查询结果。调试连续数组版本时，可以在绑定程序后检查 `lightingProgram.uniform("pointLights[0].position")`。返回 -1 表示查不到活动字段，写入会被忽略。先检查大小写、下标和字段名，再确认该字段参与最终颜色计算。只声明未使用的字段可能被编译器优化掉。

## 4. 下一步优化什么

| 遇到的问题 | 可尝试的技术 | 怎样判断有没有帮助 |
|---|---|---|
| 同一批灯被反复逐字段上传 | 把公共灯表放入 UBO，按 `std140` 组织数据 | 比较每帧更新次数，检查 CPU 与 GPU 的字段对齐 |
| 大部分灯都离当前物体很远 | 按物体筛选光源，上传索引列表 | 记录每个物体平均遍历几盏灯 |
| 一个大物体跨越多个房间，物体级列表仍然很长 | Forward+ 按屏幕分块选灯，Clustered 再按深度划分 | 比较各区域的平均灯数和最坏情况 |
| 大量不透明表面互相遮挡，光照开销较高 | 评估延迟着色，先保存可见表面属性再计算光照 | 同时测量光照耗时和 G-buffer 的带宽成本 |
| 需要更大、更灵活的灯表 | 在 OpenGL 4.3 或支持相应扩展的平台评估 SSBO | 先确认目标平台支持，当前 3.3 练习可继续使用 uniform 或 UBO |

把同样的 100 盏灯从普通 uniform 搬到缓冲区，如果片段仍遍历 100 次，光照计算量就没有减少。反过来，哪怕只用普通 uniform，把某个箱子的列表从 100 缩到 3，也能直接减少循环次数。两种优化可分别验证。


下一步可以把场景里的灯分成两组，让两个箱子分别读取不同的索引列表。先用普通 uniform 数组验证索引逻辑，之后再考虑把公共光源表放入 UBO。**索引决定读哪些灯，UBO 决定灯的数据如何存储和共享。**
