/**
 * NextSim Captain
 * @file : ScenarioArr.cpp
 * @version : 1.0
 * @author : Sujae Jeon
 */

#include <iostream>
#include <sstream>
#include <string>
#include <cstdlib>
#include <cstring>

#include <NextSim_io/RunErrors.hpp>
#include <NextSim_io/parser/ScenarioArr.hpp>

#define RAPIDJSON_HAS_STDSTRING 1
#include <rapidjson/document.h>
#include <rapidjson/error/en.h>
#include <rapidjson/istreamwrapper.h>
#include <fstream>

#include <NextSim_io/parser/ScenarioArr.hpp>
#include <NextSim_io/FilePath.hpp>

namespace NextSimIO
{
ScenarioArr::ScenarioArr()
{
    std::ifstream ifs(NextSimIO::ScenarioJSONPath.string());
    if (!ifs.is_open())
    {
        std::cout << "Loading failed (Scenario JSON): " << NextSimIO::ScenarioJSONPath << std::endl;
        return;
    }

    rapidjson::IStreamWrapper isw(ifs);
    rapidjson::Document doc;
    doc.ParseStream(isw);

    if (doc.HasParseError())
    {
        // It used to print only this and leave no scenarios, so the run stopped later on "No scenario is defined"
        NextSimIO::ReportRunError(NextSimIO::ScenarioJSONPath.string() + " could not be read: " +
                                  rapidjson::GetParseError_En(doc.GetParseError()) + " at byte " +
                                  std::to_string(doc.GetErrorOffset()));
        return;
    }

    if (doc.HasMember("Scenarios") && doc["Scenarios"].IsArray())
    {
        const rapidjson::Value& scenarios = doc["Scenarios"];
        for (rapidjson::SizeType i = 0; i < scenarios.Size(); i++)
        {
            const rapidjson::Value& scenario = scenarios[i];
            
            int id = scenario["id"].GetInt();
            std::string startTime = scenario["startTime"].GetString();
            int duration = scenario["duration"].GetInt();
            int BGTduration = scenario["BGTduration"].GetInt();
            int odID = scenario["odMatrixID"].GetInt();
            int todID = scenario["todID"].GetInt();
            bool dtaActive = false;
            std::string dtaPath;
            InputTMC tmc;
            if (scenario.HasMember("trafficCenter") && scenario["trafficCenter"].IsObject())
            {
                const rapidjson::Value& tc = scenario["trafficCenter"];
                if (tc.HasMember("signalControl") && tc["signalControl"].IsObject())
                {
                    const rapidjson::Value& sc = tc["signalControl"];
                    bool active = false;
                    double interval = 1.0;
                    if (sc.HasMember("active") && sc["active"].IsBool()) 
                        active = sc["active"].GetBool();
                    if (sc.HasMember("interval") && sc["interval"].IsNumber())
                        interval = sc["interval"].GetDouble();
                    else if (sc.HasMember("timeStep") && sc["timeStep"].IsNumber())
                        interval = sc["timeStep"].GetDouble();
                    tmc.SetSignalTMCInfo(active, interval);
                }
                if (tc.HasMember("v2x") && tc["v2x"].IsObject())
                {
                    const rapidjson::Value& v2x = tc["v2x"];
                    bool active = false;
                    double interval = 1.0;
                    if (v2x.HasMember("active") && v2x["active"].IsBool()) 
                        active = v2x["active"].GetBool();
                    if (v2x.HasMember("interval") && v2x["interval"].IsNumber())
                        interval = v2x["interval"].GetDouble();
                    else if (v2x.HasMember("timeStep") && v2x["timeStep"].IsNumber())
                        interval = v2x["timeStep"].GetDouble();
                    tmc.SetV2XTMCInfo(active, interval);
                }
            }
            if (scenario.HasMember("dta") && scenario["dta"].IsObject())
            {
                const rapidjson::Value& dta = scenario["dta"];
                if (dta.HasMember("active") && dta["active"].IsBool())
                    dtaActive = dta["active"].GetBool();
                if (dta.HasMember("path") && dta["path"].IsString())
                    dtaPath = dta["path"].GetString();
            }
            // Fallback for older formats if needed, or just use defaults
            InputScenario singleScenario(
                id,
                startTime,
                duration,
                BGTduration,
                odID,
                todID,
                tmc,
                dtaActive,
                dtaPath);
            // 시간 구간별 수요 매트릭스 (선택). 없으면 차량은 odMatrixID, 승객은 매트릭스 0 을 시나리오 전체에 쓴다.
            auto readSchedule = [&scenario](const char* key) {
                std::vector<InputDemandSegment> schedule;
                if (!scenario.HasMember(key) || !scenario[key].IsArray())
                    return schedule;
                for (const auto& item : scenario[key].GetArray())
                {
                    if (!item.IsObject() || !item.HasMember("startTime") || !item["startTime"].IsString()
                        || !item.HasMember("endTime") || !item["endTime"].IsString()
                        || !item.HasMember("matrixId") || !item["matrixId"].IsInt())
                    {
                        std::cout << "Warning: config_scenario.json " << key
                                  << ": a segment needs startTime, endTime and an integer matrixId; skipped" << std::endl;
                        continue;
                    }
                    schedule.push_back(InputDemandSegment{
                        item["startTime"].GetString(), item["endTime"].GetString(), item["matrixId"].GetInt()});
                }
                return schedule;
            };
            if (scenario.HasMember("tram") && scenario["tram"].IsObject()
                && scenario["tram"].HasMember("tsp") && scenario["tram"]["tsp"].IsBool())
                singleScenario.SetTramTSPActive(scenario["tram"]["tsp"].GetBool());
            singleScenario.SetVehicleDemandSchedule(readSchedule("vehicleDemandSchedule"));
            singleScenario.SetPassengerDemandSchedule(readSchedule("passengerDemandSchedule"));
            // 행렬별 수요 배율 (선택): {"<행렬 id>": 배율}. 없는 행렬은 1 이다.
            auto readScale = [&scenario](const char* key) {
                std::map<int, double> scale;
                if (!scenario.HasMember(key) || !scenario[key].IsObject())
                    return scale;
                for (auto it = scenario[key].MemberBegin(); it != scenario[key].MemberEnd(); ++it)
                {
                    char* end = nullptr;
                    const long matrixId = std::strtol(it->name.GetString(), &end, 10);
                    if (end == it->name.GetString() || *end != '\0' || matrixId < 0 || !it->value.IsNumber()
                        || it->value.GetDouble() < 0)
                    {
                        std::cout << "Warning: config_scenario.json " << key << ": entry \"" << it->name.GetString()
                                  << "\" needs a matrix id and a factor of 0 or more; skipped" << std::endl;
                        continue;
                    }
                    scale[static_cast<int>(matrixId)] = it->value.GetDouble();
                }
                return scale;
            };
            singleScenario.SetVehicleDemandScale(readScale("vehicleDemandScale"));
            singleScenario.SetPassengerDemandScale(readScale("passengerDemandScale"));
            m_scenarios.emplace_back(singleScenario);
        }
    }
}
} // namespace NextSimIO
