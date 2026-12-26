#include "SaveData.h"
#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"
#include <cmath>

std::string encodeSaveData(const SaveData& data)
{
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    writer.StartObject();
    writer.Key("version"); writer.Int(4);
    writer.Key("worldId"); writer.String(data.worldId.c_str(), static_cast<rapidjson::SizeType>(data.worldId.size()));
    writer.Key("playerX"); writer.Double(data.playerX);
    writer.Key("playerY"); writer.Double(data.playerY);
    writer.Key("playerZ"); writer.Double(data.playerZ);
    writer.Key("playerPitch"); writer.Double(data.playerPitch);
    writer.Key("playerYaw"); writer.Double(data.playerYaw);
    writer.Key("edits");
    writer.StartArray();
    for (const auto& edit : data.edits)
    {
        writer.StartObject();
        writer.Key("chunk"); writer.StartArray();
        writer.Int(edit.key.x); writer.Int(edit.key.y); writer.Int(edit.key.z);
        writer.EndArray();
        writer.Key("local"); writer.StartArray();
        writer.Int(edit.x); writer.Int(edit.y); writer.Int(edit.z);
        writer.EndArray();
        writer.Key("original"); writer.Uint(edit.original);
        writer.Key("current"); writer.Uint(edit.current);
        writer.EndObject();
    }
    writer.EndArray();
    writer.EndObject();
    return {buffer.GetString(), buffer.GetSize()};
}

bool decodeSaveData(const std::string& json, SaveData& data)
{
    rapidjson::Document doc;
    doc.Parse(json.c_str());
    if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("version") || !doc["version"].IsInt())
        return false;
    const int version = doc["version"].GetInt();
    if (version != 1 && version != 2 && version != 3 && version != 4)
        return false;

    SaveData parsed;
    auto readFloat = [&](const char* key, float& value) {
        if (!doc.HasMember(key) || !doc[key].IsNumber())
            return false;
        value = doc[key].GetFloat();
        return std::isfinite(value);
    };
    if (!readFloat("playerX", parsed.playerX) || !readFloat("playerY", parsed.playerY) ||
        !readFloat("playerZ", parsed.playerZ))
        return false;

    // Версия 4: id мира, в котором сделан сейв (обязателен).
    if (version >= 4)
    {
        if (!doc.HasMember("worldId") || !doc["worldId"].IsString())
            return false;
        parsed.worldId = doc["worldId"].GetString();
    }

    // Старые сохранения открываются с направлением по умолчанию.
    if (version >= 3 && (!readFloat("playerPitch", parsed.playerPitch) || !readFloat("playerYaw", parsed.playerYaw)))
        return false;

    if (version >= 2)
    {
        if (!doc.HasMember("edits") || !doc["edits"].IsArray())
            return false;
        for (const auto& item : doc["edits"].GetArray())
        {
            if (!item.IsObject() || !item.HasMember("chunk") || !item.HasMember("local") ||
                !item.HasMember("original") || !item.HasMember("current"))
                return false;
            const auto& key = item["chunk"];
            const auto& local = item["local"];
            if (!key.IsArray() || key.Size() != 3 || !local.IsArray() || local.Size() != 3)
                return false;
            for (unsigned i = 0; i < 3; ++i)
                if (!key[i].IsInt() || !local[i].IsInt())
                    return false;
            if (!item["original"].IsUint() || !item["current"].IsUint() ||
                item["original"].GetUint() > 65535 || item["current"].GetUint() > 65535 ||
                local[0].GetInt() < 0 || local[0].GetInt() >= CHUNK_SIZE_X ||
                local[1].GetInt() < 0 || local[1].GetInt() >= CHUNK_SIZE_Y ||
                local[2].GetInt() < 0 || local[2].GetInt() >= CHUNK_SIZE_Z)
                return false;
            parsed.edits.push_back({{key[0].GetInt(), key[1].GetInt(), key[2].GetInt()},
                                    local[0].GetInt(), local[1].GetInt(), local[2].GetInt(),
                                    static_cast<BlockId>(item["original"].GetUint()),
                                    static_cast<BlockId>(item["current"].GetUint())});
        }
        // Проверяем дубликаты и инварианты журнала до применения сохранения.
        WorldEdits validated;
        if (!validated.restore(parsed.edits))
            return false;
    }
    data = std::move(parsed);
    return true;
}
