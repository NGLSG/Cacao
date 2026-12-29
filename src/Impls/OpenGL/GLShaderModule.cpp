#include "Impls/OpenGL/GLShaderModule.h"
#include <cstring>
#include <string>
#include <regex>
#include <map>
#include <algorithm>

namespace Cacao
{
    static std::string FixupVulkanGLSLForOpenGL(std::string glsl, std::vector<GLSamplerPair>& pairs)
    {
        std::replace(glsl.begin(), glsl.end(), '$', '_');
        glsl = std::regex_replace(glsl,std::regex(R"(\bgl_VertexIndex\b)"),"gl_VertexID");
        glsl = std::regex_replace(glsl,std::regex(R"(\bgl_InstanceIndex\b)"),"gl_InstanceID");
        struct Resource {uint32_t set=0,binding=0;std::string type;};
        std::map<std::string,Resource> textures,samplers;
        auto layoutValue=[](const std::string& layout,const char* key,uint32_t fallback){
            std::smatch m;
            if(std::regex_search(layout,m,std::regex(std::string(key)+R"(\s*=\s*(\d+))")))
                return static_cast<uint32_t>(std::stoul(m[1]));
            return fallback;
        };
        const std::regex separate(R"(layout\s*\(([^)]*)\)\s*uniform\s+([iu]?texture\w+|sampler|samplerShadow)\s+(\w+)\s*;)");
        for(auto it=std::sregex_iterator(glsl.begin(),glsl.end(),separate);it!=std::sregex_iterator();++it){
            const auto& m=*it;Resource r{layoutValue(m[1],"set",0),layoutValue(m[1],"binding",0),m[2]};
            (r.type=="sampler"||r.type=="samplerShadow"?samplers:textures)[m[3]]=r;
        }
        std::string declarations;
        std::map<std::string,std::string> uniforms;
        const std::regex construct(R"(\b([iu]?sampler\w+)\s*\(\s*(\w+)\s*,\s*(\w+)\s*\))");
        std::string converted;size_t cursor=0;
        for(auto it=std::sregex_iterator(glsl.begin(),glsl.end(),construct);it!=std::sregex_iterator();++it){
            const auto& m=*it;
            auto t=textures.find(m[2]);auto a=samplers.find(m[3]);
            if(t==textures.end()||a==samplers.end())continue;
            std::string name="cacao_pair_t"+std::to_string(t->second.set)+"_"+std::to_string(t->second.binding)+
                "_s"+std::to_string(a->second.set)+"_"+std::to_string(a->second.binding);
            if(uniforms.emplace(name,m[1]).second){
                declarations+="uniform "+m[1].str()+" "+name+";\n";
                pairs.push_back({t->second.set,t->second.binding,a->second.set,a->second.binding,name});
            }
            converted.append(glsl,cursor,m.position()-cursor);converted+=name;cursor=m.position()+m.length();
        }
        converted.append(glsl,cursor,std::string::npos);glsl=converted;
        glsl=std::regex_replace(glsl,separate,"");
        // Texture.Load/Dimensions can use a texture directly in GLSL. Supply its own unfiltered sampler unit.
        for(const auto& [name,t]:textures){
            std::regex token("\\b"+name+"\\b");
            if(!std::regex_search(glsl,token))continue;
            std::string uniform="cacao_tex_t"+std::to_string(t.set)+"_"+std::to_string(t.binding);
            std::string type=t.type;type.replace(type.find("texture"),7,"sampler");
            glsl=std::regex_replace(glsl,token,uniform);
            declarations+="uniform "+type+" "+uniform+";\n";
            pairs.push_back({t.set,t.binding,UINT32_MAX,UINT32_MAX,uniform});
        }
        const std::regex layout(R"(layout\s*\(([^)]*)\))");
        converted.clear();cursor=0;
        for(auto it=std::sregex_iterator(glsl.begin(),glsl.end(),layout);it!=std::sregex_iterator();++it){
            auto m=*it;std::string fields=m[1];
            std::smatch set,binding;
            if(fields.find("push_constant")!=std::string::npos)
                throw std::invalid_argument("OpenGL push constants are not portable; use a uniform buffer");
            if(!std::regex_search(fields,set,std::regex(R"(\bset\s*=\s*(\d+)\b)")))continue;
            uint32_t group=static_cast<uint32_t>(std::stoul(set[1]));
            if(std::regex_search(fields,binding,std::regex(R"(\bbinding\s*=\s*(\d+)\b)")) && group){
                auto b=static_cast<uint32_t>(std::stoul(binding[1]));
                if(b>=16)throw std::invalid_argument("OpenGL multi-set supports up to 16 binding slots per group");
                fields.replace(binding.position(),binding.length(),"binding="+std::to_string(group*16+b));
            }
            fields=std::regex_replace(fields,std::regex(R"(\bset\s*=\s*\d+\s*,\s*|,\s*\bset\s*=\s*\d+|\bset\s*=\s*\d+)"),"");
            converted.append(glsl,cursor,m.position()-cursor);converted+="layout("+fields+")";cursor=m.position()+m.length();
        }
        converted.append(glsl,cursor,std::string::npos);glsl=converted;
        if(glsl.find("#version")==std::string::npos)glsl="#version 450 core\n"+glsl;
        // Insert uniforms after all preprocessor directives at the top, before any uses.
        if(!declarations.empty()){
            auto first=glsl.find('\n');size_t insert=first==std::string::npos?glsl.size():first+1;
            while(insert<glsl.size()){
                size_t end=glsl.find('\n',insert);
                std::string line=glsl.substr(insert,end==std::string::npos?std::string::npos:end-insert);
                auto nonblank=line.find_first_not_of(" \t\r");
                if(nonblank!=std::string::npos&&line[nonblank]!='#'&&line.compare(nonblank,2,"//")!=0)break;
                insert=end==std::string::npos?glsl.size():end+1;
            }
            glsl.insert(insert,declarations);
        }
        return glsl;
    }

    GLShaderModule::GLShaderModule(const ShaderBlob& blob, const ShaderCreateInfo& info)
        : m_blob(blob), m_stage(info.Stage), m_entryPoint(info.EntryPoint)
    {
        m_program = glCreateProgram();

        std::string rawStr(reinterpret_cast<const char*>(blob.Data.data()), blob.Data.size());
        while (!rawStr.empty() && (rawStr.back() == '\0' || static_cast<unsigned char>(rawStr.back()) > 127))
            rawStr.pop_back();
        std::string fixedSource = FixupVulkanGLSLForOpenGL(rawStr, m_pairs);
        const char* source = fixedSource.c_str();

        if (info.Stage == ShaderStage::Vertex)
        {
            if (!CompileShader(GL_VERTEX_SHADER, source, m_vertShader))
                return;
            glAttachShader(m_program, m_vertShader);
        }
        else if (info.Stage == ShaderStage::Fragment)
        {
            if (!CompileShader(GL_FRAGMENT_SHADER, source, m_fragShader))
                return;
            glAttachShader(m_program, m_fragShader);
        }
        else if (info.Stage == ShaderStage::Compute)
        {
            if (!CompileShader(GL_COMPUTE_SHADER, source, m_compShader))
                return;
            glAttachShader(m_program, m_compShader);
        }

        m_valid = LinkProgram();
    }

    Ref<GLShaderModule> GLShaderModule::Create(const ShaderBlob& blob, const ShaderCreateInfo& info)
    {
        return std::make_shared<GLShaderModule>(blob, info);
    }

    GLShaderModule::~GLShaderModule()
    {
        if (m_vertShader) glDeleteShader(m_vertShader);
        if (m_fragShader) glDeleteShader(m_fragShader);
        if (m_compShader) glDeleteShader(m_compShader);
        if (m_program) glDeleteProgram(m_program);
    }

    bool GLShaderModule::CompileShader(GLenum type, const char* source, GLuint& outShader)
    {
        outShader = glCreateShader(type);
        glShaderSource(outShader, 1, &source, nullptr);
        glCompileShader(outShader);

        GLint success = 0;
        glGetShaderiv(outShader, GL_COMPILE_STATUS, &success);
        if (!success)
        {
            GLint logLength = 0;
            glGetShaderiv(outShader, GL_INFO_LOG_LENGTH, &logLength);
            if (logLength > 0)
            {
                std::string log(logLength, '\0');
                glGetShaderInfoLog(outShader, logLength, nullptr, log.data());
                fprintf(stderr, "[GLShaderModule] Compile error: %s\n", log.c_str());
            }
            fprintf(stderr, "[GLShaderModule] === Full GLSL source ===\n%s\n=== End ===\n", source);
            glDeleteShader(outShader);
            outShader = 0;
            return false;
        }
        return true;
    }

    bool GLShaderModule::LinkProgram()
    {
        glLinkProgram(m_program);

        GLint success = 0;
        glGetProgramiv(m_program, GL_LINK_STATUS, &success);
        if (!success)
        {
            GLint logLength = 0;
            glGetProgramiv(m_program, GL_INFO_LOG_LENGTH, &logLength);
            if (logLength > 0)
            {
                std::string log(logLength, '\0');
                glGetProgramInfoLog(m_program, logLength, nullptr, log.data());
                fprintf(stderr, "[GLShaderModule] Link error: %s\n", log.c_str());
            }
            return false;
        }
        return true;
    }
}
