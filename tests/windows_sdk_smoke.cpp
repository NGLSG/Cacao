#include <CacaoEasy.h>
#include <windows.h>
#include <filesystem>
#include <iostream>

int wmain(int argc, wchar_t** argv)
{
    if (argc != 2) return 2;
    Cacao::EasyConfig config{};
    config.backend = Cacao::BackendType::Vulkan;
    Cacao::GraphicsPipelineCreateInfo pipeline{};
    pipeline.ColorAttachmentFormats = {Cacao::Format::RGBA8_UNORM};
    Cacao::EasyContext idle;

    // A reference to an actual exported API forces the SDK import library and
    // runtime to be linked/loaded without creating a GPU device in hosted CI.
    auto volatile entry = &Cacao::Instance::Create;
    if (!entry) return 3;
    wchar_t loaded[MAX_PATH]{};
    if (!GetModuleFileNameW(GetModuleHandleW(L"Cacao.dll"), loaded, MAX_PATH))
        return 4;
    if (!std::filesystem::equivalent(std::filesystem::path(loaded),
                                     std::filesystem::path(argv[1])))
        return 5;
    std::wcout << L"Cacao public SDK compile/link/load OK: " << loaded << std::endl;
    return 0;
}
