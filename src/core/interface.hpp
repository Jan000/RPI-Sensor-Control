#pragma once

namespace destillator {

/// Basisklasse für polymorphe Schnittstellen: virtueller Destruktor, nicht kopier-/verschiebbar.
class Interface {
public:
    Interface(const Interface&) = delete;
    Interface& operator=(const Interface&) = delete;
    Interface(Interface&&) = delete;
    Interface& operator=(Interface&&) = delete;
    virtual ~Interface() = default;

protected:
    Interface() = default;
};

}  // namespace destillator
