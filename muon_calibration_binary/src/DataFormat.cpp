#include "DataFormat.h"

std::map<uint32_t, int16_t> DataFormat::adcmap = // Some random stuff
    {
        // {51232681, 0},
        // {101830393,1},

        // {0x0cd97915, 1},
        {0x0f229ac3, 0},
        // {0x0f229ad5, 4},
        // {0x0f383f3a, 2},
        // {0x0f383f49, 3},

};

// std::map<uint32_t, int16_t> DataFormat::adcmap = // FHCal West
//     {
//
//         {0x0f229ab6, 0},
//         {0x0f229ac8, 1},
//         {0x0cd0d759, 2},
//         {0x0f229aec, 3},
//         {0x0f229ad5, 4},
//         // {0x0f383f3a, 2},
//         // {0x0f383f49, 3},
//
// };

// std::map<uint32_t, int16_t> DataFormat::adcmap = // FHCal East
//     {
//
//         {0x0f229ada, 0},
//         {0x0cd97915, 1},
//         {0x0f383f3a, 2},
//         {0x0f383f49, 3},
//         {0x0f229ac3, 4},
//         // {0x0f383f3a, 2},
//         // {0x0f383f49, 3},
//
// };

// NOTE: total_channels (const static) was removed. Its value was computed at
// static-init time, before MainWindow loads adcmap.json, so it was always the
// stale "default map size * 64". Use DataFormat::totalChannels() instead —
// it reads the current adcmap.size() at call time.

void DataFormat::setName(const char *a)
{
    snprintf(fileName, sizeof(fileName), "%s", a);
}

// ============================================================
// ADC scan (moved from Worker)
// ============================================================

bool DataFormat::ScanAdcIds(std::vector<uint32_t> &out)
{
    out.clear();
    scanProgress = 0.0;

    if (sSizeOfFile == 0)
        return false;

    FILE *f = fopen(fileName, "rb");
    if (!f)
        return false;

    uint32_t sync = 0;
    uint64_t bytesRead = 0;
    std::vector<uint32_t> buf;

    while (fread(&sync, WORD_SIZE, 1, f) == 1)
    {
        bytesRead += WORD_SIZE;

        if (sync != SYNC_WORD && sync != SYNC_WORD_ADC64)
            continue;

        EVENT_HDR_BLOCK evHdr;
        if (fread(&evHdr, sizeof(evHdr), 1, f) != 1)
            break;
        bytesRead += sizeof(evHdr);

        uint32_t BS = evHdr.length / 4;
        if (BS == 0)
            continue;

        buf.resize(BS);
        if (fread(buf.data(), sizeof(uint32_t), BS, f) != BS)
            break;
        bytesRead += BS * sizeof(uint32_t);

        uint32_t off = 0;
        while (off + 1 < BS)
        {
            uint32_t sn = buf[off++];
            uint32_t w2 = buf[off++];
            uint32_t len = w2 & 0x00FFFFFF;

            // Only add if not already present — linear scan over ≤ 10 entries is free
            bool seen = false;
            for (uint32_t s : out)
                if (s == sn)
                {
                    seen = true;
                    break;
                }
            if (!seen)
                out.push_back(sn);

            if (len == 0 || off + len > BS)
                break;
            off += len;
        }

        if (sSizeOfFile > 0)
            scanProgress = static_cast<double>(bytesRead) / static_cast<double>(sSizeOfFile);
    }

    fclose(f);
    scanProgress = 1.0;

    return !out.empty();
}

void DataFormat::setAdcMapFromIds(const std::vector<uint32_t> &ids)
{
    adcmap.clear();
    for (size_t i = 0; i < ids.size(); ++i)
        adcmap[ids[i]] = static_cast<int16_t>(i);
}