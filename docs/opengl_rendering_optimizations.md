# OpenGL 渲染优化与资源管理

在 CG_Lab 的聚光灯场景中，40 个立方体使用同一对贴图和同一个高光指数。把材质设置移到初始化阶段后，**每帧材质 uniform 写入从 120 次降到 0 次**，同时保留每个立方体独立的位置和朝向。

判断一段代码能否移出绘制循环，先问两个问题。**谁保存这个值？下一次绘制前，谁会改写它？** 下面沿着 [主程序](../src/main.cpp) 的执行路径，说明这两个问题如何决定数据更新频率、资源所有权和绑定方式。

## 1. 一份材质为什么可以跨帧复用

### 从一次绘制算起

旧版 `TexturedCube` 为每个立方体保存一份材质。循环每次都调用 `setMaterial()`，传入的三个值始终是 `0、1、64.0f`。把 [贴图材质的上传函数](../include/gl_lighting.hpp) 展开，就能看到每次调用做了什么。

| GLSL 字段 | C++ 值 | OpenGL 调用 | 含义 |
|---|---:|---|---|
| `material.diffuse` | 0 | `glUniform1i` | 从纹理单元 0 读取漫反射贴图 |
| `material.specular` | 1 | `glUniform1i` | 从纹理单元 1 读取镜面反射贴图 |
| `material.shininess` | 64.0 | `glUniform1f` | 控制镜面高光的集中程度 |

每帧共写入 `40 × 3 = 120` 次。这里的“上传”指调用 `glUniform*` 设置数值。两张 PNG 的像素在创建纹理时就已上传，旧代码也没有逐帧重新加载图片。

### 当前代码如何安排

以下片段摘自 [main.cpp](../src/main.cpp)，省略了输入处理、光照和相机更新。

```cpp
// 初始化阶段
const auto cubes = makeRandomCubes();
const t::TexturedMaterial material{0, 1, 64.0f};
container2.bind(material.diffuseUnit);
container2spec.bind(material.specularUnit);
lightingProgram.use();
t::setMaterial(lightingProgram, material);

// 每帧绘制物体时
lightingProgram.use();
for (const auto& cube : cubes) {
    lightingProgram.setMat4("model", cube.modelMatrix());
    litCube.draw();
}
```

普通 uniform 的值由链接后的 Program 保存。绘制、清屏、交换缓冲区以及临时切换到灯泡程序，都不会清掉光照程序里的材质。下帧重新绑定 `lightingProgram` 时，三个值仍然有效。

**为什么静止的立方体仍需写入 model？** 同一 Program 只有一个名为 `model` 的 uniform。画完第 40 个立方体，它保存的是第 40 个物体的矩阵。下一帧画第 1 个时必须换回去。静态场景可以预先计算矩阵来减少 CPU 运算，但当前逐物体绘制仍需逐次选择矩阵。

### 三种状态各自保存在哪里

| 保存位置 | 保存的内容 | 哪些操作需要重新设置 |
|---|---|---|
| C++ 的 `TexturedMaterial` | 两个单元编号和高光指数 | 修改 C++ 字段后，显式上传变化的值 |
| `lightingProgram` | 两个 sampler 的单元编号和高光指数 | 同一程序换材质、首次使用另一程序、程序成功重新链接 |
| OpenGL 上下文的纹理单元 | 某一目标当前绑定的纹理对象 | 其他绘制覆盖该绑定，或需要换贴图 |

例如，把木箱换成砖墙时，如果漫反射仍用单元 0，只需把砖墙纹理绑定到 0。若高光指数也从 64 变成 16，还要更新 `material.shininess`。若下一批又画木箱，需要恢复木箱的纹理和高光指数。

以后加入热重载时，成功重新链接会重置普通 uniform 值，旧的 location 也可能失效。应重新取得位置并上传参数。当前 [Program](../include/gl_program.hpp) 将位置缓存在对象中，重建 Program 可以自然地获得一份新缓存。

## 2. 每帧为什么只调用两次 glUseProgram

OpenGL 3.3 的 `glUniform*` 写入当前绑定的程序。以前每个 setter 都先调用 `use()`，即使连续写入同一个程序，也会重复绑定。现在由调用者在绘制一批物体之前绑定一次。

| 一帧中的工作 | 旧版绑定次数 | 当前绑定次数 |
|---|---:|---:|
| 光照程序，聚光灯 10 个字段、相机位置和两个矩阵 | 13 | 1 |
| 40 份材质，每份 3 个字段 | 120 | 0 |
| 40 个物体的模型矩阵 | 40 | 0 |
| 灯泡程序，投影、视图和模型矩阵 | 3 | 1 |
| **合计** | **176** | **2** |

统计只覆盖渲染循环。初始化时还会绑定一次光照程序、写入三个材质值。两批绘制仍有 41 次 draw 调用。以上数字由调用路径推算，不能直接换算成帧率提升。

在 [gl_program.hpp](../include/gl_program.hpp) 中，`assertCurrent()` 在 Debug 下查询 `GL_CURRENT_PROGRAM` 并检查它与当前对象的句柄一致。定义 `NDEBUG` 后检查会被移除。**每次切换程序后，先调用目标程序的 use()，再调用它的 setter。** 缓存 uniform location 只能减少名称查询，不能代替绑定或保存另一套材质值。

## 3. 让每个物体只保存自己的变换

[Transform](../include/gl_transform.hpp) 保存位置、欧拉角和缩放。40 个立方体共享一份材质和一个 `litCube` 网格，各自持有独立的变换。灯泡也复用这套计算。

```cpp
t::Transform lamp;
lamp.position = light.position;
lamp.scale = glm::vec3(0.2f);
lightCubeProgram.setMat4("model", lamp.modelMatrix());
```

`rotationDegrees` 的单位是度，`modelMatrix()` 内部转换为弧度。矩阵乘积为 `T × Rx × Ry × Rz × S`，按当前 GLSL 列向量约定，顶点先缩放，再依次绕 Z、Y、X 旋转，最后平移。交换顺序可能让物体绕世界原点转动。

扩展到多种不透明材质时，可以先按程序和材质分组。每组开始时绑定所需纹理、更新材质，组内只改模型矩阵。透明物体还要考虑混合所需的绘制顺序。

## 4. 光源如何共享字段和校验角度

### 组合公共数据

[gl_lighting.hpp](../include/gl_lighting.hpp) 将颜色与距离衰减分别放入 `LightColor` 和 `Attenuation`。每个光源拥有自己的数值，共用字段定义、调色逻辑和上传函数。

| 类型 | 独有的空间参数 | 组合的公共数据 |
|---|---|---|
| `DirectionalLight` | 方向 | 颜色 |
| `PointLight` | 位置 | 颜色、衰减 |
| `SpotLight` | 位置、方向、内外锥角 | 颜色、衰减 |

`setLight()` 将嵌套字段展开成 GLSL 所需的名字。例如 `spotlight.color.diffuse` 写入 `light.diffuse`。这让 C++ 可以调整结构，同时保留 [片段着色器](../shader/0.test_min/1.cast_spot_light.fs) 的接口。当前逐字段上传，不依赖 C++ 结构体的内存布局。

```cpp
spotlight.color.setColor(glm::vec3(1.0f, 0.2f, 0.2f));
spotlight.attenuation.linear = 0.09f;
spotlight.setConeDegrees(12.5f, 17.5f);
```

`setColor()` 让环境光和漫反射分别取输入颜色的 20% 和 50%，镜面分量保持白色。当前数字键修改的是点光源 `light`，实际传给物体着色器的是 `spotlight`。测试聚光灯颜色时应修改后者。

### 聚光灯为什么用角度输入、余弦输出

输入的是光轴与锥面之间的半角。着色器用两个归一化向量的点积得到夹角余弦 `theta`，再计算边缘亮度。

```glsl
float epsilon = light.cutOff - light.outerCutOff;
float intensity = clamp((theta - light.outerCutOff) / epsilon, 0.0, 1.0);
```

默认内角 12.5° 的余弦约为 0.9763，外角 17.5° 的余弦约为 0.9537。光轴附近的 `theta` 接近 1，亮度系数为 1。外锥之外系数为 0。两者之间按余弦值线性过渡。当前着色器仅将这个系数用于漫反射和镜面反射，锥外仍可能看到环境光。

`setConeDegrees()` 要求 `0 ≤ inner < outer ≤ 90°`，并检查转换成 float 后内角余弦仍严格大于外角余弦。后一个检查能拦住两个不同角度舍入为相同余弦的情况，避免分母变成零。验证通过后才一起写入两个私有字段；无效输入抛出 `std::invalid_argument`，原值保留。

## 5. 资源生命周期和绑定状态

### 先释放 GPU 资源，再销毁上下文

[main.cpp](../src/main.cpp) 先创建 [GlfwContext 和 Window](../include/window.hpp)，再创建 Program、Mesh 和 Texture2D。局部变量按构造的逆序析构，正常退出和加载失败提前返回都遵循同一顺序。

```text
创建    GLFW → 窗口和上下文 → Program → Mesh → Texture2D
销毁    Texture2D → Mesh → Program → 窗口和上下文 → GLFW
```

[GLObject](../include/gl_object.hpp) 的析构函数会调用对应的 `glDelete*`。这些调用需要有效的当前上下文。若提前手动销毁窗口，随后执行的自动析构就失去了这个条件。多窗口场景还需保证释放时对应的上下文处于当前状态。

### Buffer 为什么主动绑定，Texture2D 为什么还要恢复

两种操作都通过绑定目标选择对象，但调用结束后对状态的要求不同。

| 封装 | 旧行为的风险 | 当前行为及原因 |
|---|---|---|
| [Buffer](../include/gl_buffer.hpp) 的 `upload / uploadSub` | 绑定 B 后调用 A 的上传函数，数据可能写进 B | 先绑定自身并保留绑定，随后配置顶点属性时可直接使用该 VBO |
| [Texture2D](../include/gl_texture.hpp) 的构造、参数设置和 mipmap 生成 | 临时使用单元 0 会覆盖正在采样的贴图 | `ScopedBinding` 在当前单元记录原来的 2D 纹理，临时绑定自身，离开作用域时恢复 |

显式调用 `texture.bind(unit)` 仍会选择单元并保留绑定，供绘制使用。缓冲区也有一个特殊情况，`GL_ELEMENT_ARRAY_BUFFER` 的绑定属于 VAO 状态。上传索引前必须先绑定正确的 VAO，否则会改变其他网格的索引来源。

## 6. Mesh 如何防止错误数据进入绘制流程

[Mesh](../include/gl_mesh.hpp) 使用交错排列的 float 顶点。当前立方体每个顶点包含 3 个位置分量、3 个法线分量和 2 个 UV 分量，共 32 字节。整个数组有 288 个 float，得到 `288 × 4 ÷ 32 = 36` 个顶点。

构造函数在执行除法和上传之前检查输入，Release 下也生效。

- 顶点指针有效、字节数为正、属性列表非空。步长须为正且能整除顶点数据的字节数。
- 各属性共用同一步长，每个属性包含 1 至 4 个分量，偏移和分量总长度必须落在单个顶点内。
- 有索引数据时要求提供索引指针，索引类型只能是无符号字节、短整数或整数，字节数须能整除单个索引的大小。
- 顶点和索引数量须能用 `GLsizei` 表示。参数错误抛出 `std::invalid_argument`，数量溢出抛出 `std::overflow_error`。

非索引网格使用 `NoCreate` 初始化 EBO，直接调用 `glDrawArrays`。仅当存在索引时才创建 EBO 并使用 `glDrawElements`。这些检查覆盖数据布局，尚未逐项检查索引值是否越过顶点范围。

### 为什么有法线还要检查顶点绕序

光照使用顶点提供的法线，正反面判定使用投影后顶点在窗口中的绕序。即使光照正确，启用背面剔除后仍可能缺面。对于 [立方体数据](../include/gl_cube.hpp)，可在模型空间用下式检查三角形与声明的外法线是否一致。

```cpp
const auto geometricNormal = glm::cross(v1 - v0, v2 - v0);
const float orientation = glm::dot(geometricNormal, outwardNormal);
```

正值表示方向一致，负值表示相反，零值需要检查退化三角形或法线。原先后面、右面和顶面各有两个三角形方向相反。交换每个问题三角形的第二和第三个完整顶点，位置、法线和 UV 一起移动，修正后 12 个三角形都得到正值。若模型引入镜像变换，还应重新考虑绘制时的正面方向。

## 7. 只改 GLSL 时，怎样保证运行目录拿到新文件

程序通过 `SHADER_DIR` 读取可执行文件旁的副本。旧的 `POST_BUILD` 命令依赖主目标实际发生构建，单独编辑 GLSL 时，构建系统可能跳过复制。

[CMakeLists.txt](../CMakeLists.txt) 现在为配置时存在的 `shader`、`texture`、`model` 目录分别创建同步目标，并让 `CG_Lab` 依赖它们。构建主目标时会执行目录复制，即使 C++ 无需重新编译。目标目录通过 `$<TARGET_FILE_DIR:CG_Lab>` 跟随 Debug 或 Release 配置。

```powershell
cmake --preset windows-msvc
cmake --build --preset windows-msvc-debug --target CG_Lab
```

可在第一次构建后给片段着色器加一行注释，只重复第二条命令，再比较两个文件的哈希。

```powershell
Get-FileHash shader/0.test_min/1.cast_spot_light.fs
Get-FileHash out/build/windows-msvc/Debug/shader/0.test_min/1.cast_spot_light.fs
```

两个哈希应相同。当前方案每次构建都会执行目录复制，资源量大时要考虑复制成本。它不会自动清理源目录中已删除的旧副本，也不会让运行中的程序自动重新编译着色器。当前程序需要重新启动才能加载改动。

## 8. 验证记录与后续检查

本次改动已通过 MSVC Debug 构建。另用定义了 `NDEBUG` 的隐藏窗口测试，在 AMD Radeon 的 OpenGL 3.3 Core 上检查了聚光灯角度、12 个三角形绕序、缓冲区与纹理绑定、非法网格参数和两种绘制路径。绘制及资源释放后未检测到 OpenGL 错误。增量构建测试中，故意改动的着色器副本恢复为源码内容，exe 时间戳未变。

这些检查没有测量帧时间，也没有覆盖完整的交互画面。后续排查时可以按现象定位。

| 现象 | 优先检查 |
|---|---|
| 换材质后仍显示上一张贴图 | sampler 指向哪个单元，该单元实际绑定了哪张纹理 |
| uniform 写入触发 Debug 断言 | 最近一次 `use()` 绑定的程序是否与 setter 的接收对象一致 |
| 开启背面剔除后出现缺面 | 顶点绕序、正面约定和模型是否含镜像缩放 |
| 修改 GLSL 后画面没变化 | 运行目录副本哈希、当前构建配置、是否重新启动程序 |
