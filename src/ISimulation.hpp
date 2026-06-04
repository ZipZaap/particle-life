#pragma once

#include "Config.hpp"
#include "Particle.hpp"

#include <vector>

// ISimulation is an *interface*: it lists what every simulation backend must be
// able to do, without saying how. Both the CPU version (Simulation) and the GPU
// version (GpuSimulation) inherit from it and fill in the details.
//
// This is C++ polymorphism. main.cpp holds an ISimulation* (a pointer to "some
// simulation") and calls update() on it without caring which backend it is --
// the right version runs automatically. The closest Python analogy is a base
// class with methods that subclasses override (or "duck typing", but enforced).
//
// The `= 0` makes each method "pure virtual": there is no body here, so you
// cannot create an ISimulation directly -- only concrete subclasses.
class ISimulation
{
public:
    // A base class used through pointers MUST have a virtual destructor, so that
    // `delete`-ing via an ISimulation* correctly destroys the real subclass
    // (e.g. frees the GPU memory inside GpuSimulation). Forgetting this is a
    // classic C++ memory-leak bug.
    virtual ~ISimulation() = default;

    virtual void reset()  = 0;   // re-scatter particles
    virtual void update() = 0;   // advance one timestep

    virtual const std::vector<Particle>& particles() const = 0;
    virtual const Config&                config()    const = 0;

    // Human-readable name of the backend, for the window title.
    virtual const char* backendName() const = 0;
};
