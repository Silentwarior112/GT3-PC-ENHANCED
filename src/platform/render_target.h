// The shared panels pass a target handle without depending on a graphics API.
#pragma once
#if defined(GT3PC_NATIVE_VULKAN)
struct PcRenderTarget {};
#else
struct ID3D11RenderTargetView;
using PcRenderTarget=ID3D11RenderTargetView;
#endif
