#include "ShaderCompiler.h"
#include <iostream>
#include <fstream>
#include "Device.h"
#include "Instance.h"
#if CACAO_BACKEND_WEBGPU
#include "Impls/WebGPU/WGPUDescriptorSet.h"
#include <functional>
#include <cctype>
#include <regex>
#include <set>
#endif

namespace Cacao
{
#if CACAO_BACKEND_WEBGPU
    // Slang's reflection reports source/varying layout locations. The WGSL
    // emitter may independently reassign HLSL semantics (e.g. TEXCOORD0 to
    // location 4 when TEXCOORD1/2/3 occupy 1/2/3). Resolve its actual interface
    // by reflected variable identity, not declaration index or fixed swaps.
    static std::vector<WGPUVertexSemantic> ReflectWebGPUVertexInputs(
        slang::IComponentType* program,const ShaderBlob& blob,const std::string& entryName)
    {
        struct Reflected {WGPUVertexSemantic input;std::string name;};
        std::vector<Reflected> reflected;
        auto layout=program->getLayout();
        auto entry=layout?layout->getEntryPointByIndex(0):nullptr;
        if(!entry)throw std::runtime_error("WebGPU vertex reflection has no entry point");
        std::function<void(slang::VariableLayoutReflection*,size_t)> walk;
        walk=[&](slang::VariableLayoutReflection* v,size_t parent){
            if(!v)return;
            auto type=v->getTypeLayout();
            if(!type)return;
            const char* semanticName=v->getSemanticName();
            std::string semantic=semanticName?semanticName:"";
            for(char& c:semantic)c=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if(semantic.rfind("SV_",0)==0)return;
            bool varying=false;for(uint32_t i=0;i<v->getCategoryCount();++i)
                varying|=v->getCategoryByIndex(i)==slang::ParameterCategory::VaryingInput;
            const auto offset=v->getOffset(SLANG_PARAMETER_CATEGORY_VARYING_INPUT);
            if(offset==SLANG_UNKNOWN_SIZE||offset>UINT32_MAX||parent>UINT32_MAX-offset)return;
            if(type->getFieldCount()){
                for(uint32_t i=0;i<type->getFieldCount();++i)walk(type->getFieldByIndex(i),parent+offset);
                return;
            }
            if(!varying&&!semanticName)return;
            const auto count=type->getSize(SLANG_PARAMETER_CATEGORY_VARYING_INPUT);
            if(count>1)throw std::invalid_argument("WebGPU portable vertex input must use one location per field; split arrays/matrices into explicit vector attributes");
            const size_t index=v->getSemanticIndex();
            if(index>UINT32_MAX||!v->getName())return;
            reflected.push_back({{semantic.empty()?"-":semantic,static_cast<uint32_t>(index),
                static_cast<uint32_t>(parent+offset),UINT32_MAX},v->getName()});
        };
        for(uint32_t i=0;i<entry->getParameterCount();++i)walk(entry->getParameterByIndex(i),0);

        struct NativeInput{std::string name;uint32_t location;};
        std::vector<NativeInput> actual;
        std::string code(reinterpret_cast<const char*>(blob.Data.data()),blob.Data.size());
        auto matching=[&](size_t begin,char open,char close){
            int depth=0;for(size_t i=begin;i<code.size();++i){
                if(code[i]==open)++depth;else if(code[i]==close&&!--depth)return i;
            }throw std::runtime_error("Unbalanced generated WGSL vertex interface");
        };
        auto split=[](const std::string& fields){
            std::vector<std::string> result;size_t start=0;int paren=0,angle=0,square=0;
            for(size_t i=0;i<fields.size();++i){
                char c=fields[i];if(c=='(')++paren;else if(c==')')--paren;
                else if(c=='<')++angle;else if(c=='>')--angle;
                else if(c=='[')++square;else if(c==']')--square;
                if(c==','&&!paren&&!angle&&!square){result.push_back(fields.substr(start,i-start));start=i+1;}
            }
            result.push_back(fields.substr(start));return result;
        };
        const std::regex location(R"(@location\s*\(\s*(\d+)\s*\))");
        const std::regex parameter(R"((\w+)\s*:\s*(\w+))");
        auto append=[&](const std::string& field){
            std::smatch loc,var;
            if(!std::regex_search(field,loc,location))return;
            if(!std::regex_search(field,var,parameter))throw std::runtime_error("Invalid generated WGSL location field");
            actual.push_back({var[1],static_cast<uint32_t>(std::stoul(loc[1]))});
        };
        std::smatch function;
        if(!std::regex_search(code,function,std::regex("@vertex\\s+fn\\s+"+entryName+R"(\s*\()")))
            throw std::runtime_error("Cannot find generated WGSL vertex entry point "+entryName);
        size_t begin=function.position()+function.length()-1,end=matching(begin,'(',')');
        for(const auto& field:split(code.substr(begin+1,end-begin-1))){
            if(std::regex_search(field,location)){append(field);continue;}
            if(field.find("@builtin")!=std::string::npos)continue;
            std::smatch var;if(!std::regex_search(field,var,parameter))continue;
            std::smatch structure;
            if(!std::regex_search(code,structure,std::regex("\\bstruct\\s+"+var[2].str()+R"(\s*\{)")))
                throw std::runtime_error("Cannot resolve generated WGSL vertex input structure "+var[2].str());
            size_t body=structure.position()+structure.length()-1,close=matching(body,'{','}');
            for(const auto& member:split(code.substr(body+1,close-body-1)))append(member);
        }
        auto sourceMatches=[](const std::string& source,const std::string& native){
            if(source==native)return true;
            if(native.size()<=source.size()+1||native.compare(0,source.size(),source)!=0||native[source.size()]!='_')return false;
            return std::all_of(native.begin()+source.size()+1,native.end(),[](char c){return c>='0'&&c<='9';});
        };
        std::set<uint32_t> locations;
        size_t cursor=0;
        for(auto& native:actual){
            if(!locations.insert(native.location).second)throw std::runtime_error("Duplicate native WGSL input location");
            // Slang's generated input interface retains the reflected field
            // order, even when a field name needs a unique numeric suffix.
            auto found=std::find_if(reflected.begin()+cursor,reflected.end(),[&](const auto& r){return sourceMatches(r.name,native.name);});
            if(found==reflected.end())throw std::runtime_error("Cannot safely associate generated WGSL vertex input "+native.name+" with its Slang reflection");
            found->input.Location=native.location;cursor=static_cast<size_t>(found-reflected.begin())+1;
        }
        std::vector<WGPUVertexSemantic> result;
        for(auto& r:reflected)result.push_back(std::move(r.input));
        return result;
    }
    static bool LoadWebGPUVertexInputs(const std::filesystem::path& path,std::vector<WGPUVertexSemantic>& inputs)
    {
        std::ifstream stream(path);std::string schema;
        size_t count=0;
        if(!(stream>>schema>>count)||schema!="cacao-wgpu-vertex-v2"||count>256)return false;
        for(size_t i=0;i<count;++i){
            WGPUVertexSemantic input;
            if(!(stream>>input.Semantic>>input.SemanticIndex>>input.CanonicalLocation>>input.Location))return false;
            inputs.push_back(std::move(input));
        }
        return true;
    }
    static void StoreWebGPUVertexInputs(const std::filesystem::path& path,const std::vector<WGPUVertexSemantic>& inputs)
    {
        std::ofstream stream(path);
        stream<<"cacao-wgpu-vertex-v2 "<<inputs.size()<<"\n";
        for(auto& input:inputs)stream<<input.Semantic<<" "<<input.SemanticIndex<<" "<<input.CanonicalLocation<<" "<<input.Location<<"\n";
    }
#endif
    // Cacao descriptor binding numbers are unique within one set, independent
    // of HLSL resource class. Use Slang's own options to map register(tN/sN/bN/uN,
    // spaceM) to binding N, set M on descriptor-based targets, without requiring
    // backend-specific shader annotations. Explicit vk::binding still overrides.
    static std::vector<slang::CompilerOptionEntry> PortableBindingOptions(slang::IGlobalSession* global,const char* target)
    {
        const char* args[]={"-target",target,"-fvk-t-shift","0","all","-fvk-s-shift","0","all",
            "-fvk-b-shift","0","all","-fvk-u-shift","0","all"};
        SessionDesc parsed{};Slang::ComPtr<ISlangUnknown> lifetime;
        if(SLANG_FAILED(global->parseCommandLineArguments(static_cast<int>(sizeof(args)/sizeof(args[0])),args,&parsed,lifetime.writeRef())))
            throw std::runtime_error("Could not configure portable Slang descriptor register mapping");
        // The parser duplicates these options into the target. Copy ONLY the
        // four shifts into the session: applying both copies corrupts Slang's
        // binding assignment in the current API, as our direct compiler test demonstrates.
        std::vector<slang::CompilerOptionEntry> result;
        for(uint32_t i=0;i<parsed.compilerOptionEntryCount;++i)
            if(parsed.compilerOptionEntries[i].name==slang::CompilerOptionName::VulkanBindShiftAll)
                result.push_back(parsed.compilerOptionEntries[i]);
        if(result.size()!=4)throw std::runtime_error("Slang did not return all four portable binding shifts");
        return result;
    }

    ShaderCompiler::ShaderCompiler()
    {
    }

    ShaderCompiler::~ShaderCompiler()
    {
    }

    Ref<ShaderCompiler> ShaderCompiler::Create(BackendType backend)
    {
        auto compiler = CreateRef<ShaderCompiler>();
        compiler->Initialize(backend);
        return compiler;
    }

    void ShaderCompiler::Initialize(BackendType backend)
    {
        m_targetBackend = backend;
        if (SLANG_FAILED(createGlobalSession(m_globalSession.writeRef())))
        {
            throw std::runtime_error("Failed to create Slang global session");
        }
        SessionDesc sessionDesc = {};
        TargetDesc targetDesc = {};
        switch (backend)
        {
        case BackendType::Vulkan:
            targetDesc.format = SLANG_SPIRV;
            // The default shader profile must also run on the Vulkan 1.1 path.
            targetDesc.profile = m_globalSession->findProfile("spirv_1_3");
            break;
        case BackendType::DirectX12:
            targetDesc.format = SLANG_DXIL;
            targetDesc.profile = m_globalSession->findProfile("sm_6_6");
            break;
        case BackendType::OpenGL:
        case BackendType::OpenGLES:
            targetDesc.format = SLANG_GLSL;
            targetDesc.profile = m_globalSession->findProfile("glsl_450");
            break;
        case BackendType::DirectX11:
            targetDesc.format = SLANG_DXBC;
            targetDesc.profile = m_globalSession->findProfile("sm_5_0");
            break;
        case BackendType::Metal:
            targetDesc.format = SLANG_METAL;
            targetDesc.profile = m_globalSession->findProfile("metal");
            break;
        case BackendType::WebGPU:
            // Dawn's supported raster path consumes WGSL. Ray-tracing entry points
            // opt into SPIR-V through ShaderCreateInfo::Profile.
            targetDesc.format = SLANG_WGSL;
            break;
        default:
            throw std::runtime_error("Unsupported CacaoType in CacaoShaderCompiler");
        }
        std::vector<slang::CompilerOptionEntry> options;
        if(backend==BackendType::Vulkan)options=PortableBindingOptions(m_globalSession.get(),"spirv");
        if(backend==BackendType::WebGPU)options=PortableBindingOptions(m_globalSession.get(),"wgsl");
        if(backend==BackendType::OpenGL||backend==BackendType::OpenGLES)options=PortableBindingOptions(m_globalSession.get(),"glsl");
        sessionDesc.compilerOptionEntries=options.data();
        sessionDesc.compilerOptionEntryCount=static_cast<uint32_t>(options.size());
        sessionDesc.targetCount = 1;
        sessionDesc.targets = &targetDesc;
        if (SLANG_FAILED(m_globalSession->createSession(sessionDesc, m_session.writeRef())))
        {
            throw std::runtime_error("Failed to create Slang session");
        }
    }

    std::shared_ptr<ShaderModule> ShaderCompiler::CompileOrLoad(
        const Ref<Device>& device, const ShaderCreateInfo& info)
    {
        // Keep the Vulkan 1.1-compatible default profile for ordinary shaders.
        // Ray-query shaders can request SPIR-V 1.4 without changing that default.
        Slang::ComPtr<slang::ISession> profileSession;
        slang::ISession* compileSession = m_session.get();
        if ((m_targetBackend == BackendType::Vulkan || m_targetBackend == BackendType::WebGPU) && !info.Profile.empty())
        {
            TargetDesc targetDesc = {};
            targetDesc.format = SLANG_SPIRV;
            targetDesc.profile = m_globalSession->findProfile(info.Profile.c_str());
            if (targetDesc.profile == SLANG_PROFILE_UNKNOWN)
                throw std::runtime_error("Unknown Slang profile: " + info.Profile);
            SessionDesc sessionDesc = {};
            auto options=PortableBindingOptions(m_globalSession.get(),"spirv");
            sessionDesc.compilerOptionEntries=options.data();
            sessionDesc.compilerOptionEntryCount=static_cast<uint32_t>(options.size());
            sessionDesc.targetCount = 1;
            sessionDesc.targets = &targetDesc;
            if (SLANG_FAILED(m_globalSession->createSession(sessionDesc, profileSession.writeRef())))
                throw std::runtime_error("Failed to create Slang profile session: " + info.Profile);
            compileSession = profileSession.get();
        }
        size_t hash = CalculateHash(info);
        std::filesystem::path cachePath = m_cacheDir / (std::to_string(hash) + ".bin");
        ShaderBlob blob;
        bool canUseCache=std::filesystem::exists(cachePath);
#if CACAO_BACKEND_WEBGPU
        auto vertexCache=cachePath;vertexCache.replace_extension(".vertex-layout");
        bool reflectVertex=m_targetBackend==BackendType::WebGPU && info.Stage==ShaderStage::Vertex;
        std::vector<WGPUVertexSemantic> vertexInputs;
        if(reflectVertex&&canUseCache)canUseCache=LoadWebGPUVertexInputs(vertexCache,vertexInputs);
        auto createShader=[&](){
            auto shader=device->CreateShaderModule(blob,info);
            if(reflectVertex){
                auto wgpu=std::dynamic_pointer_cast<WGPUShaderModule>(shader);
                if(wgpu)wgpu->SetVertexSemantics(vertexInputs);
            }
            return shader;
        };
#else
        auto createShader=[&](){return device->CreateShaderModule(blob,info);};
#endif
        if (canUseCache)
        {
            std::ifstream ifs(cachePath, std::ios::binary | std::ios::ate);
            if (!ifs)
            {
                throw std::runtime_error("Failed to open shader cache file: " + cachePath.string());
            }
            std::streamsize size = ifs.tellg();
            ifs.seekg(0, std::ios::beg);
            blob.Data.resize(size);
            if (!ifs.read(reinterpret_cast<char*>(blob.Data.data()), size))
            {
                throw std::runtime_error("Failed to read shader cache file: " + cachePath.string());
            }
            blob.Hash = std::hash<std::string_view>()(
                std::string_view(reinterpret_cast<const char*>(blob.Data.data()), blob.Data.size())
            );
            return createShader();
        }
        Slang::ComPtr<slang::IBlob> diagnosticsBlob;
        Slang::ComPtr<slang::IModule> slangModule;
        slangModule = compileSession->loadModule(info.SourcePath.c_str(), diagnosticsBlob.writeRef());
        if (diagnosticsBlob && diagnosticsBlob->getBufferSize() > 0)
        {
            std::cerr << "Shader load diagnostics:\n"
                << static_cast<const char*>(diagnosticsBlob->getBufferPointer()) << std::endl;
        }
        if (!slangModule)
        {
            std::cerr << "Failed to load shader module: " << info.SourcePath << std::endl;
            return nullptr;
        }
        Slang::ComPtr<slang::IEntryPoint> entryPoint;
        SlangStage slangStage = ConvertShaderStageToSlang(info.Stage);
        SlangResult result = slangModule->findEntryPointByName(info.EntryPoint.c_str(), entryPoint.writeRef());
        if (SLANG_FAILED(result) || !entryPoint)
        {
            std::cerr << "Failed to find entry point: " << info.EntryPoint << std::endl;
            return nullptr;
        }
        std::vector<slang::IComponentType*> components;
        components.push_back(slangModule);
        components.push_back(entryPoint);
        Slang::ComPtr<slang::IComponentType> composedProgram;
        result = compileSession->createCompositeComponentType(
            components.data(),
            static_cast<SlangInt>(components.size()),
            composedProgram.writeRef(),
            diagnosticsBlob.writeRef());
        if (diagnosticsBlob && diagnosticsBlob->getBufferSize() > 0)
        {
            std::cerr << "Composition diagnostics:\n"
                << static_cast<const char*>(diagnosticsBlob->getBufferPointer()) << std::endl;
        }
        if (SLANG_FAILED(result) || !composedProgram)
        {
            std::cerr << "Failed to create composite program" << std::endl;
            return nullptr;
        }
        Slang::ComPtr<slang::IComponentType> linkedProgram;
        result = composedProgram->link(linkedProgram.writeRef(), diagnosticsBlob.writeRef());
        if (diagnosticsBlob && diagnosticsBlob->getBufferSize() > 0)
        {
            std::cerr << "Link diagnostics:\n"
                << static_cast<const char*>(diagnosticsBlob->getBufferPointer()) << std::endl;
        }
        if (SLANG_FAILED(result) || !linkedProgram)
        {
            std::cerr << "Failed to link program" << std::endl;
            return nullptr;
        }
        Slang::ComPtr<slang::IBlob> codeBlob;
        result = linkedProgram->getEntryPointCode(
            0,
            0,
            codeBlob.writeRef(),
            diagnosticsBlob.writeRef());
        if (diagnosticsBlob && diagnosticsBlob->getBufferSize() > 0)
        {
            std::cerr << "Code generation diagnostics:\n"
                << static_cast<const char*>(diagnosticsBlob->getBufferPointer()) << std::endl;
        }
        if (SLANG_FAILED(result) || !codeBlob)
        {
            std::cerr << "Failed to get entry point code" << std::endl;
            return nullptr;
        }
        blob = ConvertBlob(codeBlob.get());
#if CACAO_BACKEND_WEBGPU
        if(reflectVertex)vertexInputs=ReflectWebGPUVertexInputs(linkedProgram.get(),blob,info.EntryPoint);
#endif
        if (!blob.Data.empty())
        {
            if (!std::filesystem::exists(m_cacheDir))
            {
                std::filesystem::create_directories(m_cacheDir);
            }
            std::ofstream ofs(cachePath, std::ios::binary);
            if (ofs)
            {
                ofs.write(reinterpret_cast<const char*>(blob.Data.data()),
                          static_cast<std::streamsize>(blob.Data.size()));
                ofs.close();
#if CACAO_BACKEND_WEBGPU
                if(reflectVertex)StoreWebGPUVertexInputs(vertexCache,vertexInputs);
#endif
            }
        }
        return createShader();
    }

    std::shared_ptr<ShaderModule> ShaderCompiler::CompileLibrary(
        const Ref<Device>& device,
        const std::string& sourcePath,
        const std::vector<std::string>& entryPoints)
    {
        Slang::ComPtr<slang::IBlob> diagnosticsBlob;
        auto slangModule = m_session->loadModule(sourcePath.c_str(), diagnosticsBlob.writeRef());
        if (diagnosticsBlob && diagnosticsBlob->getBufferSize() > 0)
            std::cerr << "Library load: " << static_cast<const char*>(diagnosticsBlob->getBufferPointer()) << std::endl;
        if (!slangModule) { std::cerr << "Failed to load module: " << sourcePath << std::endl; return nullptr; }

        std::vector<Slang::ComPtr<slang::IEntryPoint>> eps(entryPoints.size());
        std::vector<slang::IComponentType*> components;
        components.push_back(slangModule);
        for (size_t i = 0; i < entryPoints.size(); i++)
        {
            auto r = slangModule->findEntryPointByName(entryPoints[i].c_str(), eps[i].writeRef());
            if (SLANG_FAILED(r) || !eps[i]) { std::cerr << "EP not found: " << entryPoints[i] << std::endl; return nullptr; }
            components.push_back(eps[i]);
        }

        Slang::ComPtr<slang::IComponentType> composed;
        auto r = m_session->createCompositeComponentType(components.data(), components.size(), composed.writeRef(), diagnosticsBlob.writeRef());
        if (SLANG_FAILED(r) || !composed) { std::cerr << "Failed to compose library" << std::endl; return nullptr; }

        Slang::ComPtr<slang::IComponentType> linked;
        r = composed->link(linked.writeRef(), diagnosticsBlob.writeRef());
        if (diagnosticsBlob && diagnosticsBlob->getBufferSize() > 0)
            std::cerr << "Library link: " << static_cast<const char*>(diagnosticsBlob->getBufferPointer()) << std::endl;
        if (SLANG_FAILED(r) || !linked) { std::cerr << "Failed to link library" << std::endl; return nullptr; }

        Slang::ComPtr<slang::IBlob> codeBlob;
        r = linked->getTargetCode(0, codeBlob.writeRef(), diagnosticsBlob.writeRef());
        if (diagnosticsBlob && diagnosticsBlob->getBufferSize() > 0)
            std::cerr << "Library codegen: " << static_cast<const char*>(diagnosticsBlob->getBufferPointer()) << std::endl;
        if (SLANG_FAILED(r) || !codeBlob)
        {
            std::cerr << "getTargetCode failed (0x" << std::hex << r << std::dec << "), trying getEntryPointCode..." << std::endl;
            // Fallback: get code for first entry point (produces a library in DXIL mode for RT shaders)
            r = linked->getEntryPointCode(0, 0, codeBlob.writeRef(), diagnosticsBlob.writeRef());
            if (diagnosticsBlob && diagnosticsBlob->getBufferSize() > 0)
                std::cerr << "EP codegen: " << static_cast<const char*>(diagnosticsBlob->getBufferPointer()) << std::endl;
            if (SLANG_FAILED(r) || !codeBlob) { std::cerr << "Failed to get library code" << std::endl; return nullptr; }
        }

        ShaderBlob blob = ConvertBlob(codeBlob.get());
        ShaderCreateInfo info;
        info.SourcePath = sourcePath;
        info.EntryPoint = entryPoints[0];
        info.Stage = ShaderStage::RayGen;
        return device->CreateShaderModule(blob, info);
    }

    void ShaderCompiler::SetCacheDirectory(const std::filesystem::path& path)
    {
        m_cacheDir = path;
        if (!std::filesystem::exists(m_cacheDir))
        {
            std::filesystem::create_directories(m_cacheDir);
        }
    }

    void ShaderCompiler::PruneCache()
    {
        if (std::filesystem::exists(m_cacheDir))
        {
            for (const auto& entry : std::filesystem::directory_iterator(m_cacheDir))
            {
                std::filesystem::remove(entry.path());
            }
        }
    }

    size_t ShaderCompiler::CalculateHash(const ShaderCreateInfo& info) const
    {
        std::string combined = info.SourcePath + "|" + info.EntryPoint + "|" + info.Profile;
        combined += "|" + std::to_string(static_cast<int>(info.Stage));
        combined += "|" + std::to_string(static_cast<int>(m_targetBackend));
        if (m_targetBackend == BackendType::Vulkan) combined += "|spirv_1_3";
        if(m_targetBackend==BackendType::WebGPU&&info.Stage==ShaderStage::Vertex)combined+="|wgpu-vertex-layout-v2";
        if(m_targetBackend==BackendType::Vulkan||m_targetBackend==BackendType::WebGPU||m_targetBackend==BackendType::OpenGL||
            m_targetBackend==BackendType::OpenGLES)combined+="|portable-descriptor-register-v2";
        if (std::filesystem::exists(info.SourcePath))
        {
            const auto lastWrite = std::filesystem::last_write_time(info.SourcePath).time_since_epoch().count();
            const auto fileSize = std::filesystem::file_size(info.SourcePath);
            combined += "|mtime=" + std::to_string(static_cast<long long>(lastWrite));
            combined += "|size=" + std::to_string(fileSize);
        }
        for (const auto& define : info.Defines)
        {
            combined += "|" + define.first + "=" + define.second;
        }
        return std::hash<std::string>()(combined);
    }

    ShaderBlob ShaderCompiler::ConvertBlob(IBlob* blob)
    {
        ShaderBlob result;
        if (!blob)
        {
            return result;
        }
        const uint8_t* ptr = reinterpret_cast<const uint8_t*>(blob->getBufferPointer());
        size_t size = blob->getBufferSize();
        if (!ptr || size == 0)
        {
            return result;
        }
        result.Data.assign(ptr, ptr + size);
        result.Hash = std::hash<std::string_view>()(
            std::string_view(reinterpret_cast<const char*>(ptr), size)
        );
        return result;
    }

    SlangStage ShaderCompiler::ConvertShaderStageToSlang(ShaderStage stage)
    {
        switch (stage)
        {
        case ShaderStage::Vertex:
            return SLANG_STAGE_VERTEX;
        case ShaderStage::Fragment:
            return SLANG_STAGE_FRAGMENT;
        case ShaderStage::Compute:
            return SLANG_STAGE_COMPUTE;
        case ShaderStage::Geometry:
            return SLANG_STAGE_GEOMETRY;
        case ShaderStage::TessellationControl:
            return SLANG_STAGE_HULL;
        case ShaderStage::TessellationEvaluation:
            return SLANG_STAGE_DOMAIN;
        case ShaderStage::RayGen:
            return SLANG_STAGE_RAY_GENERATION;
        case ShaderStage::RayMiss:
            return SLANG_STAGE_MISS;
        case ShaderStage::RayClosestHit:
            return SLANG_STAGE_CLOSEST_HIT;
        case ShaderStage::RayAnyHit:
            return SLANG_STAGE_ANY_HIT;
        case ShaderStage::RayIntersection:
            return SLANG_STAGE_INTERSECTION;
        case ShaderStage::Callable:
            return SLANG_STAGE_CALLABLE;
        case ShaderStage::Mesh:
            return SLANG_STAGE_MESH;
        case ShaderStage::Task:
            return SLANG_STAGE_AMPLIFICATION;
        default:
            return SLANG_STAGE_NONE;
        }
    }

    ShaderReflectionData ShaderCompiler::ExtractReflection(slang::IComponentType* linkedProgram, ShaderStage stage)
    {
        ShaderReflectionData data;
        auto* layout = linkedProgram->getLayout();
        if (!layout) return data;

        uint32_t paramCount = layout->getParameterCount();
        for (uint32_t i = 0; i < paramCount; i++)
        {
            auto* param = layout->getParameterByIndex(i);
            if (!param) continue;

            auto* typeLayout = param->getTypeLayout();
            if (!typeLayout) continue;

            ShaderResourceBinding binding;
            binding.Name = param->getName() ? param->getName() : "";
            binding.Set = param->getBindingSpace();
            binding.Binding = param->getBindingIndex();
            binding.StageFlags = stage;

            auto kind = typeLayout->getKind();
            switch (kind)
            {
            case slang::TypeReflection::Kind::ConstantBuffer:
                binding.Type = DescriptorType::UniformBuffer;
                break;
            case slang::TypeReflection::Kind::Resource:
            {
                auto shape = typeLayout->getType()->getResourceShape();
                if (shape & SLANG_STRUCTURED_BUFFER)
                    binding.Type = DescriptorType::StorageBuffer;
                else if (shape & SLANG_TEXTURE_BUFFER)
                    binding.Type = DescriptorType::StorageBuffer;
                else
                    binding.Type = DescriptorType::SampledImage;
                break;
            }
            case slang::TypeReflection::Kind::SamplerState:
                binding.Type = DescriptorType::Sampler;
                break;
            default:
                binding.Type = DescriptorType::UniformBuffer;
                break;
            }

            data.ResourceBindings.push_back(binding);
        }
        return data;
    }

    bool ShaderCompiler::ValidateShaderAgainstLayout(
        const ShaderReflectionData& reflection,
        const DescriptorSetLayoutCreateInfo& layout,
        std::string& outError)
    {
        for (auto& shaderBinding : reflection.ResourceBindings)
        {
            bool found = false;
            for (auto& layoutBinding : layout.Bindings)
            {
                if (layoutBinding.Binding == shaderBinding.Binding &&
                    shaderBinding.Set == 0)
                {
                    if (layoutBinding.Type != shaderBinding.Type)
                    {
                        outError = "Binding " + std::to_string(shaderBinding.Binding) +
                            " '" + shaderBinding.Name + "': shader expects " +
                            std::to_string(static_cast<int>(shaderBinding.Type)) +
                            " but layout has " +
                            std::to_string(static_cast<int>(layoutBinding.Type));
                        return false;
                    }
                    found = true;
                    break;
                }
            }
            if (!found && shaderBinding.Set == 0)
            {
                outError = "Shader binding " + std::to_string(shaderBinding.Binding) +
                    " '" + shaderBinding.Name + "' not found in layout";
                return false;
            }
        }
        return true;
    }

    std::vector<DescriptorSetLayoutCreateInfo> ShaderCompiler::CreateLayoutsFromReflection(
        const ShaderReflectionData& reflection)
    {
        std::map<uint32_t, DescriptorSetLayoutCreateInfo> setMap;
        for (auto& rb : reflection.ResourceBindings)
        {
            auto& layout = setMap[rb.Set];
            DescriptorSetLayoutBinding b{};
            b.Binding = rb.Binding;
            b.Type = rb.Type;
            b.Count = rb.Count;
            b.StageFlags = rb.StageFlags;
            layout.Bindings.push_back(b);
        }
        std::vector<DescriptorSetLayoutCreateInfo> result;
        for (auto& [_, info] : setMap)
            result.push_back(std::move(info));
        return result;
    }

    std::vector<DescriptorSetLayoutCreateInfo> ShaderCompiler::CreateLayoutsFromReflection(
        const std::vector<ShaderReflectionData>& reflections)
    {
        std::map<uint32_t, std::map<uint32_t, DescriptorSetLayoutBinding>> merged;
        for (auto& refl : reflections)
        {
            for (auto& rb : refl.ResourceBindings)
            {
                auto [slot, inserted] = merged[rb.Set].try_emplace(rb.Binding,
                    DescriptorSetLayoutBinding{rb.Binding, rb.Type, rb.Count, rb.StageFlags, {}});
                if (!inserted)
                    slot->second.StageFlags |= rb.StageFlags;
            }
        }
        std::vector<DescriptorSetLayoutCreateInfo> result;
        for (auto& [_, bindings] : merged)
        {
            DescriptorSetLayoutCreateInfo info{};
            for (auto& [__, b] : bindings)
                info.Bindings.push_back(b);
            result.push_back(std::move(info));
        }
        return result;
    }
}
