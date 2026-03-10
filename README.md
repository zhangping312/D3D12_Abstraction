# D3D12 Framework

基于《Introduction to 3D Game Programming with DirectX 12》一书的统一学习框架，参考了 [DiligentEngine](https://github.com/DiligentGraphics/DiligentEngine) 的代码质量标准。

## 项目结构

```
Framework/
├── xmake.lua                   # xmake 构建配置
├── README.md                   # 本文件
├── Assets/                     # 资源文件
│   ├── Shaders/               # HLSL 着色器 (按章节组织)
│   ├── Textures/              # 纹理资源 (37个 DDS/BMP 文件)
│   └── Models/                # 模型文件 (skull.txt, car.txt, soldier.m3d)
├── Include/                    # 头文件
│   ├── Core/                  # 核心框架
│   │   ├── Prerequisites.hpp  # 公共包含和类型定义
│   │   ├── Exception.hpp      # 异常处理
│   │   ├── Application.hpp    # 主应用程序类
│   │   └── GameTimer.hpp      # 高精度计时器
│   ├── Graphics/              # 图形相关
│   │   ├── D3D12Helpers.hpp   # D3D12 辅助类和工具
│   │   ├── UploadBuffer.hpp   # 上传缓冲区模板
│   │   ├── d3dx12.h           # D3D12 辅助头文件
│   │   └── ...
│   ├── Math/                  # 数学工具
│   │   └── MathHelper.hpp     # 数学辅助函数
│   ├── Level/                 # 关卡/场景系统
│   │   ├── Level.hpp          # 关卡基类
│   │   └── LevelManager.hpp   # 关卡管理器
│   └── Levels/                # 具体关卡实现
│       ├── Level_Ch04_InitDirect3D.hpp
│       ├── Level_Ch06_Box.hpp
│       └── ...
├── Source/                    # 源文件
│   ├── Core/
│   ├── Graphics/
│   ├── Level/
│   ├── Levels/
│   └── Main.cpp              # 入口点
└── ThirdParty/               # 第三方库
    └── imgui/                # Dear ImGui (可选)
```

## 构建说明

### 前置条件

- Windows 10/11
- Visual Studio 2019 或更高版本 (Build Tools)
- [xmake](https://xmake.io/) 构建工具
- Windows SDK (包含 DirectX 12)

### 安装 xmake

```powershell
# 使用 winget
winget install xmake

# 或使用 scoop
scoop install xmake

# 或下载安装包
# https://github.com/xmake-io/xmake/releases
```

### 构建步骤

```bash
# 进入 Framework 目录
cd Framework

# 配置项目 (首次运行)
xmake f -m release

# 构建
xmake

# 运行
xmake run
```

### 常用命令

```bash
# Debug 构建
xmake f -m debug
xmake

# 生成 Visual Studio 解决方案
xmake project -k vsxmake

# 或使用快捷任务
xmake vs

# 清理构建
xmake clean

# 完全清理 (包括缓存)
xmake clean-all

# 查看详细构建信息
xmake -v
```

### 可选：添加 ImGui 支持

1. 下载 [Dear ImGui](https://github.com/ocornut/imgui)
2. 将文件放置到 `ThirdParty/imgui/` 目录
3. 确保包含 `backends/imgui_impl_win32.cpp` 和 `backends/imgui_impl_dx12.cpp`
4. 重新运行 `xmake` 即可自动检测

## 章节对应的关卡 (27个示例)

| 章节 | 关卡类名 | 描述 | 状态 |
|------|---------|------|------|
| Ch04 | Level_Ch04_InitDirect3D | Direct3D 12 初始化 | ✅ 完整实现 |
| Ch06 | Level_Ch06_Box | 绘制彩色立方体 | ✅ 完整实现 |
| Ch07 | Level_Ch07_Shapes | 绘制多个几何体 | ⏳ 框架就绪 |
| Ch07 | Level_Ch07_LandAndWaves | 地形和波浪 | ⏳ 框架就绪 |
| Ch08 | Level_Ch08_LitColumns | 光照柱子 | ⏳ 框架就绪 |
| Ch08 | Level_Ch08_LitWaves | 光照波浪 | ⏳ 框架就绪 |
| Ch09 | Level_Ch09_Crate | 纹理箱子 | ⏳ 框架就绪 |
| Ch09 | Level_Ch09_TexWaves | 纹理波浪 | ⏳ 框架就绪 |
| Ch10 | Level_Ch10_Blend | Alpha 混合 | ⏳ 框架就绪 |
| Ch11 | Level_Ch11_Stencil | 模板镜像 | ⏳ 框架就绪 |
| Ch12 | Level_Ch12_TreeBillboards | 几何着色器广告牌 | ⏳ 框架就绪 |
| Ch13 | Level_Ch13_VecAdd | 向量加法计算着色器 | ⏳ 框架就绪 |
| Ch13 | Level_Ch13_Blur | 高斯模糊 | ⏳ 框架就绪 |
| Ch13 | Level_Ch13_WavesCS | GPU 波浪模拟 | ⏳ 框架就绪 |
| Ch13 | Level_Ch13_SobelFilter | Sobel 边缘检测 | ⏳ 框架就绪 |
| Ch14 | Level_Ch14_BasicTessellation | 基础曲面细分 | ⏳ 框架就绪 |
| Ch14 | Level_Ch14_BezierPatch | 贝塞尔曲面 | ⏳ 框架就绪 |
| Ch15 | Level_Ch15_CameraAndDynamicIndexing | 第一人称相机 | ⏳ 框架就绪 |
| Ch16 | Level_Ch16_InstancingAndCulling | 实例化和视锥体裁剪 | ⏳ 框架就绪 |
| Ch17 | Level_Ch17_Picking | 物体拾取 | ⏳ 框架就绪 |
| Ch18 | Level_Ch18_CubeMap | 静态立方体贴图 | ⏳ 框架就绪 |
| Ch18 | Level_Ch18_DynamicCube | 动态立方体贴图 | ⏳ 框架就绪 |
| Ch19 | Level_Ch19_NormalMap | 法线贴图 | ⏳ 框架就绪 |
| Ch20 | Level_Ch20_Shadows | 阴影贴图 | ⏳ 框架就绪 |
| Ch21 | Level_Ch21_SSAO | 屏幕空间环境光遮蔽 | ⏳ 框架就绪 |
| Ch22 | Level_Ch22_Quaternions | 四元数动画 | ⏳ 框架就绪 |
| Ch23 | Level_Ch23_SkinnedMesh | 骨骼动画 | ⏳ 框架就绪 |

> **注意**: "框架就绪" 表示 Level 类和着色器已创建，但实际渲染代码需要从原章节迁移。

## 架构设计

### Level 系统

每个示例都实现为一个 `Level` 子类，主要方法包括：

```cpp
class MyLevel : public Level
{
public:
    void OnLoad(Application* app) override;    // 加载时调用
    void OnUnload() override;                  // 卸载时调用
    void OnResize(uint32 w, uint32 h) override; // 窗口大小改变
    void Update(const GameTimer& timer) override;  // 更新逻辑
    void Render(const GameTimer& timer) override;  // 渲染
    void OnGUI() override;                     // ImGui 界面

    LEVEL_CLASS_TYPE(MyLevel)  // 定义关卡名称
};
```

### 注册关卡

在 `Main.cpp` 中注册关卡：

```cpp
LevelManager::Instance().RegisterLevel<MyLevel>("描述文字");
```

## 代码风格

本项目遵循 [DiligentEngine](https://github.com/DiligentGraphics/DiligentEngine) 的代码风格：

- 类成员变量使用 `m_` 前缀
- 静态成员变量使用 `s_` 前缀
- 使用 `UniquePtr`, `SharedPtr`, `ComPtr` 智能指针别名
- 常量使用驼峰命名，如 `MaxLights`
- 宏使用 `FW_` 前缀

## 许可证

本项目基于书籍示例代码，仅供学习使用。

## 参考资源

- [Introduction to 3D Game Programming with DirectX 12](http://www.d3dcoder.net/d3d12.htm)
- [DiligentEngine](https://github.com/DiligentGraphics/DiligentEngine)
- [DirectX 12 Programming Guide](https://docs.microsoft.com/en-us/windows/win32/direct3d12/directx-12-programming-guide)
