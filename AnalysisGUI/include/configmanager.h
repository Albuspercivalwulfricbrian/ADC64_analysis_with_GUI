#ifndef CONFIGMANAGER
#define CONFIGMANAGER

#include <iostream>
#include <map>
#include <fstream>
#include <string>
#include <json.hpp>

class ConfigManager
{
public:
    ConfigManager(int id, const std::string &name, double leftBoundary, double rightBoundary,
                  bool UseSpline, bool UseSmartScope, bool SignalNegative,
                  bool UseFourierFiltering, double FrequencyCutoff, bool UseFitPeaks,
                  bool RestoreClippedEvents = false)
        : id(id), name(name), leftBoundary(leftBoundary), rightBoundary(rightBoundary),
          UseSpline(UseSpline), UseSmartScope(UseSmartScope), SignalNegative(SignalNegative),
          UseFourierFiltering(UseFourierFiltering), FrequencyCutoff(FrequencyCutoff),
          UseFitPeaks(UseFitPeaks), RestoreClippedEvents(RestoreClippedEvents) {}

    static void saveToJson(const std::string &filename, const std::map<int, ConfigManager *> &channels)
    {
        nlohmann::json j;

        for (const auto &channel : channels)
        {
            j["channels"][std::to_string(channel.first)] = {
                {"name", channel.second->name},
                {"left_boundary", channel.second->leftBoundary},
                {"right_boundary", channel.second->rightBoundary},
                {"Use_Spline", channel.second->UseSpline},
                {"Use_Smart_Area", channel.second->UseSmartScope},
                {"Signal_is_Negative", channel.second->SignalNegative},
                {"Use_Fourier_Filtering", channel.second->UseFourierFiltering},
                {"Fourier_Filtering_Cutoff", channel.second->FrequencyCutoff},
                {"Use_Fit_Peaks", channel.second->UseFitPeaks},
                {"Restore_Clipped_Events", channel.second->RestoreClippedEvents}};
        }

        std::ofstream file(filename);
        if (file.is_open())
        {
            file << j.dump(4);
            file.close();
        }
        else
        {
            std::cerr << "Не удалось открыть файл для записи: " << filename << std::endl;
        }
    }

    static std::map<int, ConfigManager *> loadFromJson(const std::string &filename)
    {
        nlohmann::json j;
        std::ifstream file(filename);
        if (file.is_open())
        {
            file >> j;
            file.close();

            std::map<int, ConfigManager *> channels = {};
            for (const auto &item : j["channels"].items())
            {
                int id = std::stoi(item.key());
                const auto &channelInfo = item.value();

                bool useFitPeaks = false;
                if (channelInfo.contains("Use_Fit_Peaks"))
                {
                    useFitPeaks = channelInfo["Use_Fit_Peaks"].get<bool>();
                }

                bool restoreClipped = false;
                if (channelInfo.contains("Restore_Clipped_Events"))
                {
                    restoreClipped = channelInfo["Restore_Clipped_Events"].get<bool>();
                }

                channels[id] = new ConfigManager(id,
                                                 channelInfo["name"].get<std::string>(),
                                                 channelInfo["left_boundary"].get<double>(),
                                                 channelInfo["right_boundary"].get<double>(),
                                                 channelInfo["Use_Spline"].get<bool>(),
                                                 channelInfo["Use_Smart_Area"].get<bool>(),
                                                 channelInfo["Signal_is_Negative"].get<bool>(),
                                                 channelInfo["Use_Fourier_Filtering"].get<bool>(),
                                                 channelInfo["Fourier_Filtering_Cutoff"].get<double>(),
                                                 useFitPeaks,
                                                 restoreClipped);
            }
            return channels;
        }
        else
        {
            std::cerr << "Не удалось открыть файл для чтения: " << filename << std::endl;
            throw std::runtime_error("Ошибка при загрузке данных");
        }
    }

    static bool loadMapSelective(const std::string &filename,
                                 std::map<int, ConfigManager *> &channels)
    {
        std::ifstream file(filename);
        if (!file.is_open())
        {
            std::cerr << "loadMapSelective: cannot open " << filename << "\n";
            return false;
        }
        nlohmann::json j;
        try
        {
            file >> j;
        }
        catch (const std::exception &e)
        {
            std::cerr << "loadMapSelective: parse error: " << e.what() << "\n";
            return false;
        }
        if (!j.contains("channels") || !j["channels"].is_object())
            return false;

        static const char *required[] = {
            "name", "left_boundary", "right_boundary",
            "Use_Spline", "Use_Smart_Area", "Signal_is_Negative",
            "Use_Fourier_Filtering", "Use_Fit_Peaks"};

        for (const auto &item : j["channels"].items())
        {
            int id = std::stoi(item.key());
            auto it = channels.find(id);
            if (it == channels.end() || !it->second)
                continue;

            const auto &v = item.value();
            for (const char *k : required)
                if (!v.contains(k))
                {
                    std::cerr << "loadMapSelective: channel " << id
                              << " missing '" << k << "' — aborting\n";
                    return false;
                }

            auto *c = it->second;
            try
            {
                c->name = v["name"].get<std::string>();
                c->leftBoundary = v["left_boundary"].get<double>();
                c->rightBoundary = v["right_boundary"].get<double>();
                c->UseSpline = v["Use_Spline"].get<bool>();
                c->UseSmartScope = v["Use_Smart_Area"].get<bool>();
                c->SignalNegative = v["Signal_is_Negative"].get<bool>();
                c->UseFourierFiltering = v["Use_Fourier_Filtering"].get<bool>();
                c->UseFitPeaks = v["Use_Fit_Peaks"].get<bool>();
                c->RestoreClippedEvents = v.contains("Restore_Clipped_Events")
                                              ? v["Restore_Clipped_Events"].get<bool>()
                                              : false;
                c->FrequencyCutoff = v.contains("Fourier_Filtering_Cutoff")
                                         ? v["Fourier_Filtering_Cutoff"].get<double>()
                                         : 0.0;
            }
            catch (const std::exception &e)
            {
                std::cerr << "loadMapSelective: channel " << id
                          << " bad value: " << e.what() << " — aborting\n";
                return false;
            }
        }
        return true;
    }

public:
    int id;
    std::string name;
    double leftBoundary;
    double rightBoundary;
    bool UseSpline;
    bool UseSmartScope;
    bool SignalNegative;
    bool UseFourierFiltering;
    double FrequencyCutoff;
    bool UseFitPeaks;
    bool RestoreClippedEvents;
};

#endif // CONFIGMANAGER