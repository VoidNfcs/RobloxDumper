namespace rtti
{
    std::string get(uintptr_t objectAddress);
    uintptr_t getModuleImageSize();
    std::unordered_map<std::string, uintptr_t> scan(
        const std::vector<std::string>& symbols
    );
    std::unordered_map<std::string, std::vector<uintptr_t>> scanAll(
        const std::vector<std::string>& symbols,
        uintptr_t startOffset = 0x8000000,
        uintptr_t endOffset = 0,
        size_t maxCandidatesPerSymbol = 32
    );
}