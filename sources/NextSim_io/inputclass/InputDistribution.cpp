/**
 * NextSim Captain
 * @file : InputDistribution.cpp
 * @version : 1.0
 * @author : Jeyun Kim
 */

#include <cmath>
#include <random>
#include <math.h>

#include <NextSim_io/inputclass/InputDistribution.hpp>

namespace NextSimIO
{
std::mt19937& DistributionEngine()
{
    static thread_local std::mt19937 engine(std::random_device {}());
    return engine;
}

void SeedDistributionEngine(std::uint32_t seed)
{
    DistributionEngine().seed(seed);
}

InputDistribution::InputDistribution(std::string vehdist, double vehmax, 
                      double vehmean, double vehmin, double vehsd)
    : m_vehDist(vehdist), m_vehMax(vehmax), m_vehMean(vehmean), m_vehMin(vehmin), m_vehSD(vehsd) {}

double InputDistribution::GenValue(){
    return GenValue(DistributionEngine());
}

double InputDistribution::GenValue(std::mt19937& generator){
    double value = -1;

    if (m_vehDist == "Normal")
    {
        std::normal_distribution<double> Ndist(m_vehMean, m_vehSD);
        while (value < m_vehMin || m_vehMax < value) {
            value = Ndist(generator);
        }
    }
    else if (m_vehDist == "LogNormal")
    {
        // mean and sd are those of the value itself (as for the ToC response times), so the
        // log-space parameters come from them. The old code took the log of the lognormal
        // draw, which gave a normal distribution with this mean and sd instead.
        if (m_vehMean <= 0.0 || m_vehSD <= 0.0)
            return m_vehMean;
        const double sigma2 = std::log1p(m_vehSD * m_vehSD / (m_vehMean * m_vehMean));
        const double mu = std::log(m_vehMean) - 0.5 * sigma2;
        std::lognormal_distribution<double> LNdist(mu, std::sqrt(sigma2));
        while (value < m_vehMin || m_vehMax < value) {
            value = LNdist(generator);
        }
    }

    return value;
}
} // namespace NextSimIO