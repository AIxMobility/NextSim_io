/**
 * NextSim Captain
 * @file InputV2X.hpp
 * @version : 1.3
 * @author : Elena
 */

#pragma once

#ifndef INPUTV2X_HPP
#define INPUTV2X_HPP

#include <optional>
#include <string>
#include <vector>

namespace NextSimIO
{
/**
 * @struct InputMsgDelivery
 * @brief Delivery model of one V2X message type: "latency" [s] and "lossRate" (0-1)
 */
struct InputMsgDelivery
{
    double latency = 0.0;  // seconds from send to the receiver's inbox
    double lossRate = 0.0; // probability that one delivery to one receiver is lost
};

/**
 * @struct MsgConfig
 * @brief Common on/off, interval and delivery settings for one V2X message category
 */
struct MsgConfig
{
    bool active = false;
    int interval = 1; // seconds
    InputMsgDelivery delivery;
};

struct InputGuideResponseTimeInfo
{
    std::string dist = "Normal";
    double max = 0.0;
    double mean = 0.0;
    double min = 0.0;
    double sd = 0.0;
};

struct InputGuideResponseInfo
{
    double complianceRate = 1.0;
    InputGuideResponseTimeInfo advisoryResponseTime{"Normal", 2.5, 1.5, 0.8, 0.4};
    InputGuideResponseTimeInfo mandatoryResponseTime{"Normal", 0.8, 0.5, 0.2, 0.15};
};

struct InputGuideInfo
{
    bool active = false;
    std::string type = "Advisory";
    double targetSpeed = 0.0;
    double complianceRate = 1.0;
    /** Guide.randomSeed when the config gives one (non-negative integer); empty (absent or "run") = follow the run seed */
    std::optional<unsigned int> randomSeed;
    /** Experimental, default off: ARM never exceeds a Guide target speed (Guide.armGuideSpeedCap) */
    bool armGuideSpeedCap = false;
    InputGuideResponseTimeInfo advisoryResponseTime{"Normal", 2.5, 1.5, 0.8, 0.4};
    InputGuideResponseTimeInfo mandatoryResponseTime{"Normal", 0.8, 0.5, 0.2, 0.15};
    InputGuideResponseInfo hdvResponse{0.7,
        {"Normal", 2.5, 1.5, 0.8, 0.4},
        {"Normal", 0.8, 0.5, 0.2, 0.15}};
    InputGuideResponseInfo autoResponse{1.0,
        {"Normal", 0.8, 0.5, 0.2, 0.15},
        {"Normal", 0.2, 0.1, 0.05, 0.04}};
};

struct InputGuideLaneMapEntry
{
    int link = 0;
    std::vector<int> lanes;
    int toLane = -1;
};

struct InputGuideTargetInfo
{
    std::vector<int> link;
    std::vector<int> lane;
    std::vector<InputGuideLaneMapEntry> laneMap;
    double startPos = 0.0;
    double endPos = 0.0;
    double upstreamDistance = 0.0;
};

struct InputGuideScenarioInfo
{
    int id = 0;
    bool active = false;
    std::string type = "Advisory";
    std::string action = "Speed";
    int targetLane = -1;
    double targetSpeed = 0.0;
    double startTime = 0.0;
    double endTime = 0.0;
    double repeatInterval = 0.0;
    /** "reception" (default), "decelDistance" (Speed only) or "sectionStart" */
    std::string applyFrom = "reception";
    double applyDecel = 0.0; // m/s^2, decelDistance braking rate; 0 = rampDecel, else the vehicle's deceleration
    double rampDecel = 0.0;  // m/s^2, commanded-speed fall rate; 0 = step change
    double rampAccel = 0.0;  // m/s^2, commanded-speed rise rate; 0 = step change
    InputGuideTargetInfo target;
};

/**
 * @struct InputV2XConfig
 * @brief Consolidated configuration for V2X (Range + Message switches)
 */
struct InputV2XConfig
{
    double v2iRange = 300.0;
    /** V2XConfig.MessageRecord: write every delivery attempt to the V2XMessage result table */
    bool messageRecord = false;
    MsgConfig debugLog;
    MsgConfig position;
    MsgConfig trafficInfo;
    MsgConfig signal;
    MsgConfig roadEvent;
    MsgConfig speedLimit;
    InputGuideInfo guide;
    /** V2XMessage.Guide.latency / lossRate */
    InputMsgDelivery guideDelivery;
    std::vector<InputGuideScenarioInfo> guideScenarios;

    /**
     * @brief Collision warning configuration shared by RTOR / straight conflict checks
     */
    struct {
        bool active = false;
        double straightRange = 100.0; // m
        double rtorRange = 50.0;      // m
        double DRACThreshold = 3.4;   // m/s^2
        int interval = 1;             // seconds
        InputMsgDelivery delivery;
    } collisionWarn;
};

/**
 * @class InputV2X
 * @brief Class for V2X input data management
 */
class InputV2X
{
public:
    InputV2X() = default;

    /**
     * @brief Store the parsed V2X configuration
     * @param config V2X configuration loaded from the input parser
     */
    void SetConfig(InputV2XConfig config) { m_config = config; }

    /**
     * @brief Return the parsed V2X configuration
     * @return Stored V2X configuration
     */
    const InputV2XConfig& GetConfig() const { return m_config; }

private:
    InputV2XConfig m_config;
};
} // namespace NextSimIO

#endif
