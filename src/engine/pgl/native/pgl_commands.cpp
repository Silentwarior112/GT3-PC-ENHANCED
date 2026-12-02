#include "engine/pgl/native/pgl_commands.h"
#include "engine/pgl/native/gs_tex1.h"
#include <algorithm>
#include <cstring>

namespace pglr {
gt3::AssetView CmdList::retainFile(const File &file)
{
    if (!file || file->empty())
        return {};
    if (std::find(files_.begin(), files_.end(), file) == files_.end())
        files_.push_back(file);
    return {file->data(), file->size()};
}

const CmdList::File *CmdList::fileOwner(gt3::AssetView view) const
{
    if (!view.data)
        return nullptr;
    for (const auto &file : files_) {
        if (gt3::AssetView{file->data(), file->size()}.contains(view.data, view.size))
            return &file;
    }
    return nullptr;
}

void *CmdList::add(CmdType t, size_t bytes)
{
    size_t at = data_.size();
    size_t total = 16 + ((bytes + 15) & ~(size_t)15);

    data_.resize(at + total);
    data_[at] = (uint8_t)t;
    offs_.push_back(at);
    keys_.push_back(0);                     /* PC: (set_last_key: the resolved runs' structure keys) */
    return &data_[at + 16];
}

CmdModel &CmdList::addModel(const PglrModelPart &part)
{
    const int count = part.preXyz ? std::clamp(part.preXyzCount, 0, 64) : 0;
    const size_t bytes = count * 3 * sizeof(float);
    auto *cmd = static_cast<CmdModel *>(add(CMD_MODEL, sizeof(CmdModel) + bytes));
    cmd->part = part;
    cmd->part.preXyz = nullptr;
    cmd->part.preXyzCount = count;
    if (count)
        std::memcpy(cmd + 1, part.preXyz, bytes);
    return *cmd;
}

bool CmdList::addTex1(const void *image, uint32_t base, gt3::AssetView file, std::optional<uint64_t> sourceTex0)
{
    gstex::Tex1Header header{};
    if (image) {
        if (file.data ? !file.contains(image, sizeof(header)) : !gt3::supportsRelocatedAssets)
            return false;
        std::memcpy(&header, image, sizeof(header));
    }

    auto table = [&](uint32_t address, size_t bytes) {
        if (file.data)
            return file.resolve(image, header.self, address, bytes);
        return reinterpret_cast<const uint8_t *>(static_cast<uintptr_t>(address));
    };
    size_t textureBytes = header.textureBytes();
    size_t uploadBytes = header.uploadBytes();
    const auto *textures = table(header.tex, textureBytes);
    const auto *uploads = table(header.xfer, uploadBytes);
    if ((textureBytes && !textures) || (uploadBytes && !uploads))
        return false;

    uint32_t bytes = image ? static_cast<uint32_t>(sizeof(header) + textureBytes + uploadBytes) : 0;
    uint8_t *snapshot;
    if (sourceTex0) {
        auto *cmd = static_cast<CmdTexSource *>(add(CMD_TEX_SOURCE, sizeof(CmdTexSource) + bytes));
        *cmd = {image, base, *sourceTex0, bytes, file};
        snapshot = reinterpret_cast<uint8_t *>(cmd + 1);
    } else {
        auto *cmd = static_cast<CmdTex1 *>(add(CMD_TEX1_UPLOAD, sizeof(CmdTex1) + bytes));
        *cmd = {image, base, bytes, file};
        snapshot = reinterpret_cast<uint8_t *>(cmd + 1);
    }
    if (bytes)
        std::memcpy(snapshot, &header, sizeof(header));
    if (textureBytes)
        std::memcpy(snapshot + sizeof(header), textures, textureBytes);
    if (uploadBytes)
        std::memcpy(snapshot + sizeof(header) + textureBytes, uploads, uploadBytes);
    return true;
}

}
