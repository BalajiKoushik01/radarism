#pragma once
#include <memory>
#include "sigan/live/source.hpp"

namespace sigan::live {

struct SourceSpec {
    enum Kind { Sim, Stream, Scope } kind = Sim;
    SimSpec sim;
    StreamSpec stream;
    ScopeSpec scope;
};

inline std::unique_ptr<Source> make_source(const SourceSpec& s) {
    switch (s.kind) {
        case SourceSpec::Stream: return std::make_unique<StreamSource>(s.stream);
        case SourceSpec::Scope: return std::make_unique<ScopeSource>(s.scope);
        default: return std::make_unique<SimSource>(s.sim);
    }
}

}  // namespace sigan::live
