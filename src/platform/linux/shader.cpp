#include <d3dcompiler.h>
#include <vkd3d_shader.h>
#include <atomic>
#include <cstring>
#include <vector>

namespace {
class Blob final : public ID3DBlob {
public:
    Blob(const void *data, size_t size) : bytes_(size) { if(size) memcpy(bytes_.data(),data,size); }
    HRESULT QueryInterface(REFIID iid,void **out) override
    {
        if(!out) return E_POINTER;
        *out=nullptr;
        if(iid!=__uuidof(ID3DBlob) && iid!=__uuidof(IUnknown)) return E_NOINTERFACE;
        *out=this;AddRef();return S_OK;
    }
    ULONG AddRef() override {return ++refs_;}
    ULONG Release() override {auto n=--refs_;if(!n)delete this;return n;}
    void *GetBufferPointer() override {return bytes_.data();}
    SIZE_T GetBufferSize() override {return bytes_.size();}
private:
    std::atomic<ULONG> refs_{1};
    std::vector<unsigned char> bytes_;
};
}
extern "C" HRESULT WINAPI D3DCompile(const void *data,SIZE_T size,const char *name,
    const D3D_SHADER_MACRO *macros,ID3DInclude *include,const char *entry,const char *profile,
    UINT,UINT,ID3DBlob **code,ID3DBlob **errors)
{
    if(code) *code=nullptr;
    if(errors) *errors=nullptr;
    if(!data || !entry || !profile || !code || include) return E_INVALIDARG;
    std::vector<vkd3d_shader_macro> defines;
    if(macros) for(auto m=macros;m->Name;++m) defines.push_back({m->Name,m->Definition});
    vkd3d_shader_preprocess_info pre{};
    pre.type=VKD3D_SHADER_STRUCTURE_TYPE_PREPROCESS_INFO;
    pre.macros=defines.data();pre.macro_count=(unsigned)defines.size();
    vkd3d_shader_hlsl_source_info hlsl{};
    hlsl.type=VKD3D_SHADER_STRUCTURE_TYPE_HLSL_SOURCE_INFO;hlsl.next=&pre;
    hlsl.entry_point=entry;hlsl.profile=profile;
    vkd3d_shader_compile_option options[]={{VKD3D_SHADER_COMPILE_OPTION_API_VERSION,VKD3D_SHADER_API_VERSION_2_2}};
    vkd3d_shader_compile_info info{};
    info.type=VKD3D_SHADER_STRUCTURE_TYPE_COMPILE_INFO;info.next=&hlsl;
    info.source={data,size};info.source_type=VKD3D_SHADER_SOURCE_HLSL;
    info.target_type=VKD3D_SHADER_TARGET_DXBC_TPF;info.source_name=name;
    info.log_level=VKD3D_SHADER_LOG_WARNING;info.options=options;info.option_count=1;
    vkd3d_shader_code output{};char *messages=nullptr;
    int rc=vkd3d_shader_compile(&info,&output,&messages);
    if(messages && errors) *errors=new Blob(messages,strlen(messages)+1);
    if(rc>=0) *code=new Blob(output.code,output.size);
    vkd3d_shader_free_messages(messages);vkd3d_shader_free_shader_code(&output);
    return rc>=0?S_OK:E_FAIL;
}
