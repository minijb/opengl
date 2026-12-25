# docs

项目文档目录。

| 文档 | 内容 |
|---|---|
| [LearnOpenGL 4.5 · 帧缓冲](opengl_framebuffers.md) | 从默认帧缓冲到 FBO，查看倒影纹理、摘下深度附件、对彩窗和风车一起做后处理 |
| [LearnOpenGL 4.4 · 面剔除](opengl_face_culling.md) | 用风车模型观察正反面、顶点绕序、线框和镜像变换 |
| [LearnOpenGL 4.3 · 混合](opengl_blending.md) | 风车岛的两扇彩窗，分四组实验观察 discard、Alpha 混合、绘制顺序与深度写入 |
| [LearnOpenGL 4.2 · 模板测试](opengl_stencil_testing.md) | 用风车岛对照模板写入、黑白掩码和轮廓描边，区分比较掩码与写掩码 |
| [CG_Lab 使用与原理 01 · 从顶点到像素](opengl_library_01.md) | [可运行三角形](examples/triangle.cpp) · 跟读 Window、GLObject、Program、Mesh 和 Transform，手算像素、对照实验与复习题 |
| [CG_Lab 使用与原理 02 · 从模型文件到一次绘制](opengl_model_loading.md) | 跟读 [SubMesh 与 ModelMaterial](opengl_model_loading.md#submesh)，手算 [AABB 包围盒与自动居中](opengl_model_loading.md#aabb)，对照 LearnOpenGL 源码，复现贴图调色实验，比较加载方案 |
| [跟读 Model 加载 · 从四个顶点到两个实例](opengl_model_walkthrough.md) | 从 Buffer、VAO 和纹理推导 Model 的四张表，手算父子变换，跟着六个断点读源码，再尝试单独给左实例换色和从头重写 |
| [OpenGL 渲染优化与资源管理](opengl_rendering_optimizations.md) | 从 40 个立方体看 uniform 复用、程序绑定、光源与变换、资源生命周期和 CMake 增量同步 |
| [多光源渲染：如何告诉 GPU 有几盏灯](opengl_multiple_lights.md) | 用 uniform 控制光源数量，对照 Godot、Unity URP 和 Three.js 的光源索引与着色器变体 |
| [graphics_api_data_structures.md](graphics_api_data_structures.md) | 图形 API 常用数据结构调研报告(句柄、顶点布局、uniform/UBO、批处理、资源管理,含 8 个开源项目源码实例与优缺点分析) |
| [modern_cpp_idioms.md](modern_cpp_idioms.md) | 现代 C++ 惯用法报告([[nodiscard]] 防丢弃返回值、CRTP 编译期多态,含本项目 gl_object.hpp 实战拆解与 C++20/23 演进) |
| [jj_tutorial.md](jj_tutorial.md) | Jujutsu(jj)简明使用教程(与 git 的心智模型差异、命令对照表、本仓库共置工作流、为什么不要裸 git commit、undo/split/squash 救场手册) |
