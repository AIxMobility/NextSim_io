/**
 * NextSim Captain
 * @file : V2XArr.cpp
 * @version : 2.2
 * @author : Elena
 */

#include <NextSim_io/inputclass/InputV2X.hpp>
#include <NextSim_io/parser/V2XArr.hpp>
#include <NextSim_io/FilePath.hpp>
#include <rapidjson/document.h>
#include <rapidjson/istreamwrapper.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

namespace NextSimIO
{
V2XArr::V2XArr()
    : V2XArr(NextSimIO::V2XConfigJSONPath,
             NextSimIO::GuideConfigJSONPath,
             NextSimIO::GuideScenarioJSONPath)
{
}

V2XArr::V2XArr(const std::filesystem::path& configPath)
    : V2XArr(configPath, std::filesystem::path(), std::filesystem::path())
{
}

V2XArr::V2XArr(const std::filesystem::path& configPath, const std::filesystem::path& guideConfigPath)
    : V2XArr(configPath, guideConfigPath, std::filesystem::path())
{
}

V2XArr::V2XArr(const std::filesystem::path& configPath,
               const std::filesystem::path& guideConfigPath,
               const std::filesystem::path& guideScenarioPath)
{
    InputV2X consolidatedV2X;
    InputV2XConfig config;

    std::ifstream configIfs(configPath.string());
    if (!configIfs.is_open())
    {
        return;
    }

    rapidjson::IStreamWrapper isw(configIfs);
    rapidjson::Document doc;
    doc.ParseStream(isw);
    if (doc.HasParseError())
    {
        return;
    }

    // "latency" [s] and "lossRate" (0-1) of one message type; absent keys keep 0 (no delay, no loss)
    auto readDelivery = [](const rapidjson::Value& value, const char* name, InputMsgDelivery& target) {
        auto number = [&](const char* key, double& out) {
            if (!value.HasMember(key)) return;
            if (!value[key].IsNumber())
                throw std::runtime_error(std::string("config_v2x.json ") + name + "." + key + " must be a number");
            out = value[key].GetDouble();
        };
        number("latency", target.latency);
        number("lossRate", target.lossRate);
        if (!std::isfinite(target.latency) || target.latency < 0.0)
            throw std::runtime_error(std::string("config_v2x.json ") + name + ".latency must be >= 0 seconds");
        if (!(target.lossRate >= 0.0 && target.lossRate <= 1.0))
            throw std::runtime_error(std::string("config_v2x.json ") + name + ".lossRate must be within [0, 1]");
    };

    auto readMsgConfig = [&readDelivery](const rapidjson::Value& parent, const char* key, MsgConfig& target) {
        if (!parent.HasMember(key)) return;
        const auto& value = parent[key];
        if (!value.IsObject()) return;
        if (value.HasMember("active")) target.active = value["active"].GetBool();
        if (value.HasMember("interval")) target.interval = value["interval"].GetInt();
        readDelivery(value, key, target.delivery);
    };

    auto readResponseTime = [](const rapidjson::Value& parent,
                               const char* key,
                               InputGuideResponseTimeInfo& target) {
        if (!parent.HasMember(key) || !parent[key].IsObject()) return;
        const auto& value = parent[key];
        if (value.HasMember("dist") && value["dist"].IsString()) target.dist = value["dist"].GetString();
        if (value.HasMember("max") && value["max"].IsNumber()) target.max = value["max"].GetDouble();
        if (value.HasMember("mean") && value["mean"].IsNumber()) target.mean = value["mean"].GetDouble();
        if (value.HasMember("min") && value["min"].IsNumber()) target.min = value["min"].GetDouble();
        if (value.HasMember("sd") && value["sd"].IsNumber()) target.sd = value["sd"].GetDouble();
    };

    auto validResponseTime = [](const InputGuideResponseTimeInfo& info) {
        const bool validDist = info.dist == "Normal" || info.dist == "LogNormal";
        return validDist && info.min >= 0.0 && info.min <= info.mean &&
               info.mean <= info.max && info.sd >= 0.0;
    };

    auto readResponseInfo = [&](const rapidjson::Value& parent,
                                const char* key,
                                InputGuideResponseInfo& target) {
        if (!parent.HasMember(key) || !parent[key].IsObject()) return;
        const auto& value = parent[key];
        if (value.HasMember("complianceRate") && value["complianceRate"].IsNumber())
            target.complianceRate = value["complianceRate"].GetDouble();
        if (value.HasMember("responseTime") && value["responseTime"].IsObject())
        {
            const auto& responseTime = value["responseTime"];
            readResponseTime(responseTime, "Advisory", target.advisoryResponseTime);
            readResponseTime(responseTime, "Mandatory", target.mandatoryResponseTime);
        }
    };

    auto validResponseInfo = [&](const InputGuideResponseInfo& info) {
        return info.complianceRate >= 0.0 && info.complianceRate <= 1.0 &&
               validResponseTime(info.advisoryResponseTime) &&
               validResponseTime(info.mandatoryResponseTime) &&
               info.advisoryResponseTime.min >= info.mandatoryResponseTime.max;
    };

    auto readGuideResponses = [&](const rapidjson::Value& parent) {
        if (!parent.HasMember("GuideResponse") || !parent["GuideResponse"].IsObject()) return;
        const auto& response = parent["GuideResponse"];
        readResponseInfo(response, "HDV", config.guide.hdvResponse);
        readResponseInfo(response, "Auto", config.guide.autoResponse);
        if (!validResponseInfo(config.guide.hdvResponse) ||
            !validResponseInfo(config.guide.autoResponse))
        {
            std::cerr << "[Guide Log][Config] Invalid Guide configuration; Guide is disabled." << std::endl;
            config.guide.active = false;
        }
    };

    auto readIntArray = [](const rapidjson::Value& parent, const char* key) {
        std::vector<int> values;
        if (!parent.HasMember(key) || !parent[key].IsArray()) return values;
        for (const auto& item : parent[key].GetArray())
        {
            if (item.IsInt()) values.push_back(item.GetInt());
        }
        return values;
    };

    auto readGuideScenarios = [&](const rapidjson::Value& parent) {
        if (!parent.HasMember("GuideScenario") || !parent["GuideScenario"].IsArray()) return;
        config.guideScenarios.clear();
        for (const auto& scenario : parent["GuideScenario"].GetArray())
        {
            if (!scenario.IsObject()) continue;

            InputGuideScenarioInfo info;
            if (scenario.HasMember("id") && scenario["id"].IsInt()) info.id = scenario["id"].GetInt();
            if (scenario.HasMember("active") && scenario["active"].IsBool()) info.active = scenario["active"].GetBool();
            if (scenario.HasMember("type") && scenario["type"].IsString()) info.type = scenario["type"].GetString();
            if (scenario.HasMember("action") && scenario["action"].IsString()) info.action = scenario["action"].GetString();
            if (scenario.HasMember("targetLane") && scenario["targetLane"].IsInt()) info.targetLane = scenario["targetLane"].GetInt();
            if (scenario.HasMember("targetSpeed") && scenario["targetSpeed"].IsNumber()) info.targetSpeed = scenario["targetSpeed"].GetDouble();
            if (scenario.HasMember("startTime") && scenario["startTime"].IsNumber()) info.startTime = scenario["startTime"].GetDouble();
            if (scenario.HasMember("endTime") && scenario["endTime"].IsNumber()) info.endTime = scenario["endTime"].GetDouble();
            if (scenario.HasMember("repeatInterval") && scenario["repeatInterval"].IsNumber()) info.repeatInterval = scenario["repeatInterval"].GetDouble();
            // Optional; an invalid value rejects the rule below.
            if (scenario.HasMember("applyFrom")) info.applyFrom = scenario["applyFrom"].IsString() ? scenario["applyFrom"].GetString() : "";
            for (auto [key, field] : {std::pair<const char*, double*>{"applyDecel", &info.applyDecel},
                                      {"rampDecel", &info.rampDecel}, {"rampAccel", &info.rampAccel}})
                if (scenario.HasMember(key)) *field = scenario[key].IsNumber() ? scenario[key].GetDouble() : -1.0;

            if (scenario.HasMember("target") && scenario["target"].IsObject())
            {
                const auto& target = scenario["target"];
                info.target.link = readIntArray(target, "link");
                info.target.lane = readIntArray(target, "lane");
                if (target.HasMember("laneMap"))
                {
                    if (!target["laneMap"].IsArray())
                        throw std::runtime_error("Guide target.laneMap must be an array");
                    for (const auto& entry : target["laneMap"].GetArray())
                    {
                        if (!entry.IsObject() || !entry.HasMember("link") || !entry["link"].IsInt() ||
                            !entry.HasMember("toLane") || !entry["toLane"].IsInt() ||
                            entry["toLane"].GetInt() < 0 || !entry.HasMember("lanes") ||
                            !entry["lanes"].IsArray() || entry["lanes"].Empty())
                            throw std::runtime_error("Invalid Guide target.laneMap entry");
                        InputGuideLaneMapEntry mapped;
                        mapped.link = entry["link"].GetInt();
                        mapped.toLane = entry["toLane"].GetInt();
                        for (const auto& lane : entry["lanes"].GetArray())
                        {
                            if (!lane.IsInt() || lane.GetInt() < 0 ||
                                std::find(mapped.lanes.begin(), mapped.lanes.end(), lane.GetInt()) != mapped.lanes.end())
                                throw std::runtime_error("Invalid Guide target.laneMap lanes");
                            mapped.lanes.push_back(lane.GetInt());
                        }
                        if (std::any_of(info.target.laneMap.begin(), info.target.laneMap.end(),
                            [&](const auto& old) { return old.link == mapped.link; }))
                            throw std::runtime_error("Duplicate Guide target.laneMap link");
                        info.target.laneMap.push_back(std::move(mapped));
                    }
                }
                if (target.HasMember("startPos") && target["startPos"].IsNumber()) info.target.startPos = target["startPos"].GetDouble();
                if (target.HasMember("endPos") && target["endPos"].IsNumber()) info.target.endPos = target["endPos"].GetDouble();
                if (target.HasMember("upstreamDistance") && target["upstreamDistance"].IsNumber()) info.target.upstreamDistance = target["upstreamDistance"].GetDouble();
            }

            const bool validType = info.type == "Advisory" || info.type == "Mandatory";
            const bool validAction = info.action == "Speed" || info.action == "LaneChange";
            const bool validApplyFrom = info.applyFrom == "reception" || info.applyFrom == "sectionStart" ||
                                        (info.applyFrom == "decelDistance" && info.action == "Speed");
            const bool validValues = info.id > 0 &&
                                     (info.action != "LaneChange" ||
                                      (info.targetLane >= 0 && !info.target.link.empty() &&
                                       !info.target.lane.empty())) &&
                                     info.targetSpeed >= 0.0 &&
                                     info.startTime >= 0.0 &&
                                     info.endTime >= info.startTime &&
                                     info.repeatInterval >= 0.0 &&
                                     info.target.startPos >= 0.0 &&
                                     info.target.endPos >= info.target.startPos &&
                                     info.target.upstreamDistance >= 0.0 &&
                                     validApplyFrom && info.applyDecel >= 0.0 &&
                                     info.rampDecel >= 0.0 && info.rampAccel >= 0.0;
            if (!validType || !validAction || !validValues)
            {
                std::cerr << "[Guide Log][Config] Invalid GuideScenario ignored." << std::endl;
                continue;
            }
            if (info.action == "LaneChange" &&
                std::find(info.target.lane.begin(), info.target.lane.end(), info.targetLane) != info.target.lane.end())
                std::cerr << "[Guide Log][Config] targetLane also belongs to source lanes; those vehicles keep their lane.\n";

            config.guideScenarios.push_back(info);
        }
    };

    auto readGuide = [&](const rapidjson::Value& guide) {
        if (guide.HasMember("active") && guide["active"].IsBool()) config.guide.active = guide["active"].GetBool();
        if (guide.HasMember("type") && guide["type"].IsString()) config.guide.type = guide["type"].GetString();
        if (guide.HasMember("targetSpeed") && guide["targetSpeed"].IsNumber()) config.guide.targetSpeed = guide["targetSpeed"].GetDouble();
        if (guide.HasMember("complianceRate") && guide["complianceRate"].IsNumber()) config.guide.complianceRate = guide["complianceRate"].GetDouble();
        // Explicit non-negative integer: fixed Guide seed. Absent or "run": the run seed.
        if (guide.HasMember("randomSeed"))
        {
            const auto& seed = guide["randomSeed"];
            if (seed.IsUint()) config.guide.randomSeed = seed.GetUint();
            else if (!(seed.IsString() && std::string(seed.GetString()) == "run"))
                std::cerr << "[Guide Log][Config] Guide.randomSeed must be a non-negative integer or \"run\"; "
                             "the run seed is used." << std::endl;
        }
        if (guide.HasMember("armGuideSpeedCap") && guide["armGuideSpeedCap"].IsBool())
            config.guide.armGuideSpeedCap = guide["armGuideSpeedCap"].GetBool();
        if (guide.HasMember("responseTime") && guide["responseTime"].IsObject())
        {
            const auto& responseTime = guide["responseTime"];
            readResponseTime(responseTime, "Advisory", config.guide.advisoryResponseTime);
            readResponseTime(responseTime, "Mandatory", config.guide.mandatoryResponseTime);
        }
        config.guide.hdvResponse.complianceRate = config.guide.complianceRate;
        config.guide.hdvResponse.advisoryResponseTime = config.guide.advisoryResponseTime;
        config.guide.hdvResponse.mandatoryResponseTime = config.guide.mandatoryResponseTime;
        readGuideResponses(guide);

        const bool validType = config.guide.type == "Advisory" || config.guide.type == "Mandatory";
        const bool validValues = config.guide.targetSpeed >= 0.0 &&
                                 config.guide.complianceRate >= 0.0 && config.guide.complianceRate <= 1.0;
        const bool validResponse = validResponseTime(config.guide.advisoryResponseTime) &&
                                   validResponseTime(config.guide.mandatoryResponseTime) &&
                                   config.guide.advisoryResponseTime.min >= config.guide.mandatoryResponseTime.max &&
                                   validResponseInfo(config.guide.hdvResponse) &&
                                   validResponseInfo(config.guide.autoResponse);
        if (!validType || !validValues || !validResponse)
        {
            std::cerr << "[Guide Log][Config] Invalid Guide configuration; Guide is disabled." << std::endl;
            config.guide.active = false;
        }
    };

    if (doc.HasMember("V2XConfig") && doc["V2XConfig"].IsObject())
    {
        const rapidjson::Value& v2xConfig = doc["V2XConfig"];
        if (v2xConfig.HasMember("V2IRange")) config.v2iRange = v2xConfig["V2IRange"].GetDouble();
        if (v2xConfig.HasMember("MessageRecord") && v2xConfig["MessageRecord"].IsBool())
            config.messageRecord = v2xConfig["MessageRecord"].GetBool();
        readMsgConfig(v2xConfig, "V2XDebugLog", config.debugLog);
    }

    if (doc.HasMember("V2XMessage") && doc["V2XMessage"].IsObject())
    {
        const rapidjson::Value& msg = doc["V2XMessage"];
        readMsgConfig(msg, "Position", config.position);
        readMsgConfig(msg, "TrafficInfo", config.trafficInfo);
        readMsgConfig(msg, "Signal", config.signal);
        readMsgConfig(msg, "RoadEvent", config.roadEvent);
        readMsgConfig(msg, "SpeedLimit", config.speedLimit);
        if (msg.HasMember("CollisionWarn") && msg["CollisionWarn"].IsObject())
        {
            const auto& collisionWarn = msg["CollisionWarn"];
            if (collisionWarn.HasMember("active")) config.collisionWarn.active = collisionWarn["active"].GetBool();
            if (collisionWarn.HasMember("range") && collisionWarn["range"].IsObject())
            {
                const auto& range = collisionWarn["range"];
                if (range.HasMember("straight")) config.collisionWarn.straightRange = range["straight"].GetDouble();
                if (range.HasMember("rtor")) config.collisionWarn.rtorRange = range["rtor"].GetDouble();
            }
            if (collisionWarn.HasMember("DRACThreshold")) config.collisionWarn.DRACThreshold = collisionWarn["DRACThreshold"].GetDouble();
            if (collisionWarn.HasMember("interval")) config.collisionWarn.interval = collisionWarn["interval"].GetInt();
            readDelivery(collisionWarn, "CollisionWarn", config.collisionWarn.delivery);
        }

        if (msg.HasMember("Guide") && msg["Guide"].IsObject())
        {
            readGuide(msg["Guide"]);
            readDelivery(msg["Guide"], "Guide", config.guideDelivery);
        }
        readGuideResponses(msg);
        readGuideScenarios(msg);
    }

    if (!guideConfigPath.empty())
    {
        std::ifstream guideIfs(guideConfigPath.string());
        if (guideIfs.is_open())
        {
            rapidjson::IStreamWrapper guideIsw(guideIfs);
            rapidjson::Document guideDoc;
            guideDoc.ParseStream(guideIsw);
            if (!guideDoc.HasParseError())
            {
                if (guideDoc.HasMember("Guide") && guideDoc["Guide"].IsObject())
                    readGuide(guideDoc["Guide"]);
                readGuideResponses(guideDoc);
                readGuideScenarios(guideDoc);
            }
        }
    }

    if (!guideScenarioPath.empty())
    {
        std::ifstream guideScenarioIfs(guideScenarioPath.string());
        if (guideScenarioIfs.is_open())
        {
            rapidjson::IStreamWrapper guideScenarioIsw(guideScenarioIfs);
            rapidjson::Document guideScenarioDoc;
            guideScenarioDoc.ParseStream(guideScenarioIsw);
            if (guideScenarioDoc.HasParseError() || !guideScenarioDoc.IsObject() ||
                !guideScenarioDoc.HasMember("GuideScenario") ||
                !guideScenarioDoc["GuideScenario"].IsArray())
            {
                std::cerr << "[Guide Log][Config] Invalid Guide scenario file; Guide is disabled." << std::endl;
                config.guide.active = false;
                config.guideScenarios.clear();
            }
            else
            {
                readGuideScenarios(guideScenarioDoc);
            }
        }
    }

    consolidatedV2X.SetConfig(config);
    m_v2xs.push_back(consolidatedV2X);
}
} // namespace NextSimIO
