#pragma once

#include "Config.hpp"
#include "Particle.hpp"

#include <vector>

// ISimulation is an *interface*: it lists what every simulation backend must be
// able to do, without saying how. Both the CPU version (Simulation) and the GPU
// version (GpuSimulation) inherit from it and fill in the details.
class ISimulation
{
public:
    // A base class used through pointers MUST have a virtual destructor, so that
    // `delete`-ing via an ISimulation* correctly destroys the real subclass
    // (e.g. frees the GPU memory inside GpuSimulation).
    virtual ~ISimulation() = default;

    virtual void reset()  = 0;
    virtual void update() = 0;

    virtual const std::vector<Particle>& particles() const = 0;
    virtual const Config&                config()    const = 0;

    virtual const char* backendName() const = 0;
};
