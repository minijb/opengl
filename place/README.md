# place/ —— 学习记录存档

每推进一课、`src/main.cpp` 被改写成新章节时，**上一版原样存档到这里**。
这些 `.cpp` 不参与构建（CMake 只编译 `src/` 里显式列出的文件），纯粹是
"这门课我走到哪了、每一步封装是怎么长出来的"的实物记录。

## 存档一览

| 文件 | 课程章节 | 这一版学到什么 |
|---|---|---|
| `main_3.3.shaders_class_handwritten.cpp` | 1.getting_started/3.3 | 手写裸 GL 流程：`ReadFile` + 手动编译/链接 + 每帧 `glGetUniformLocation`，末尾手动 `glDeleteXXX`（CRTP 封装前的原始版，git 40ba011） |
| `main_3.3.shaders_class.cpp` | 1.getting_started/3.3 | 首次用手写流程换装 CRTP/RAII：`Program::fromFiles` + `Mesh` 属性表 + `setVec3`（自动 use + location 缓存），末尾 `glDeleteXXX` 全部消失 |
| `main_4.2.textures_combined.cpp` | 1.getting_started/4.2 | `Texture2D` 首次登场：`fromFile` + 双纹理单元 + 索引 Mesh(EBO)，`program.setInt` 接 sampler |
| `main_5.1.transformations.cpp` | 1.getting_started/5.1 | `glm` 变换矩阵首次登场：`translate`/`rotate` + `setMat4` + `glfwGetTime` 动画 |
| `main_6.3.coordinate_systems_multiple.cpp` | 1.getting_started/6.3 | MVP 三矩阵分工 + 深度测试 + 环绕摄像机 + 10 个立方体 |
| `main_7.3.camera_mouse_zoom.cpp` | 1.getting_started/7.3 | FPS 摄像机：WASD + 鼠标 yaw/pitch + 滚轮 fov + deltaTime |
| `main_2.1.basic_lighting_diffuse.cpp` | 2.lighting/2.1 | 法线 + 环境光/漫反射 + 双着色器（物体/灯泡） |
| `main_4.2.lighting_maps_specular_map.cpp` | 2.lighting/4.2 | 光照贴图：漫反射 map(container2) + 镜面 map(container2_specular)，`TexturedMaterial` 存纹理单元号 + shininess，练习1 灯泡颜色跟随光源 |
| `main_5.1.light_casters_directional.cpp` | 2.lighting/5.1 | 平行光 `DirectionalLight`：光源拆成三种形状、`setLight` 带 prefix，无位置/无衰减/无灯泡立方体 |
| `main_6.multiple_lights.cpp` | 2.lighting/6 | 多光源箱子场景，包含平行光、六盏彩色点光源、相机手电筒和固定聚光灯 |
| `main_1.model_loading_windmill.cpp` | 3.model_loading/1 | 风车岛模型、栈桥与河灯，镜像相机绘制湖面倒影 |
| `main_1.1.depth_testing.cpp` | 4.advanced_opengl/1.1 | 双平面分屏实验，空格交换顺序、X 切换相交、D 查看深度 |
| `main_1.2.depth_testing_view_windmill.cpp` | 4.advanced_opengl/1.2 | 风车岛深度测试，空格反转子网格顺序、Z 对比原始深度和线性深度 |
| `main_2.stencil_testing_windmill.cpp` | 4.advanced_opengl/2 | 风车岛描边，M 显示模板、空格切换 GL_ALWAYS 和 GL_NOTEQUAL |
| `main_3.2.blending_sort_windmill.cpp` | 4.advanced_opengl/3 | 风车岛彩窗，F1–F4 对比透明片段丢弃、Alpha 混合、排序与深度写入 |
| `main_4.face_culling_windmill.cpp` | 4.advanced_opengl/4 | 风车岛面剔除，F1–F4 对比正反面、绕序和镜像，L 切换线框 |

## 版本链

```
place/main_3.3.shaders_class_handwritten.cpp  ← 手写裸 GL 原始版(git 40ba011)
  └─ place/main_3.3.shaders_class.cpp   ← 裸 GL → GLObject<CRTP> 封装
      └─ place/main_4.2.textures_combined.cpp  ← Texture2D 首次登场
          └─ place/main_5.1.transformations.cpp  ← glm 变换矩阵首次登场
              └─ place/main_6.3.coordinate_systems_multiple.cpp  ← MVP + 深度测试
                  └─ place/main_7.3.camera_mouse_zoom.cpp  ← FPS 自由摄像机
                      └─ place/main_2.1.basic_lighting_diffuse.cpp  ← 环境光/漫反射
                          └─ place/main_4.2.lighting_maps_specular_map.cpp  ← 光照贴图(漫反射+镜面)
                              └─ place/main_5.1.light_casters_directional.cpp  ← 平行光 directional
                                  └─ place/main_6.multiple_lights.cpp  ← 多光源与光源数组
                                      └─ place/main_1.model_loading_windmill.cpp  ← 风车岛、栈桥与湖面倒影
                                          └─ place/main_1.1.depth_testing.cpp  ← 双平面深度测试
                                              └─ place/main_1.2.depth_testing_view_windmill.cpp  ← 风车岛深度可视化
                                                  └─ place/main_2.stencil_testing_windmill.cpp  ← 风车岛模板测试与描边
                                                      └─ place/main_3.2.blending_sort_windmill.cpp  ← 彩窗混合与排序
                                                          └─ place/main_4.face_culling_windmill.cpp  ← 面剔除与顶点绕序
                                                              └─ src/main.cpp（当前）← 4.advanced_opengl/5 帧缓冲与后处理

(3.x materials 系列未存档，直接从 2.1 跳到 4.2)
```

## 约定

- 文件名 = `main_<章节号>.<章节名>.cpp`，与 `shader/` 目录的章节命名一致；
- 存档只增不改：后来发现旧代码有问题，也不回头改这里的文件（git 负责"改"，这里负责"留"）。
