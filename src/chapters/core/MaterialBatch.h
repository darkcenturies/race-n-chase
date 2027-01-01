#pragma once

// A single draw can dirty the per-draw uniform ring and both texture sets.
// Combine only adjacent descriptor slots, preserving gaps and dynamic offsets.
template<class Set> struct RncMaterialBatch {
    Set sets[3];
    unsigned dirty;
    RncMaterialBatch() : dirty(0) {}
    void change(unsigned slot, Set set) {
        sets[slot]=set;
        dirty |= 1u << slot;
    }
    template<class Emit> void flush(Emit emit) const {
        for (unsigned pos=0; pos<3;) {
            if (!(dirty & (1u<<pos))) { ++pos; continue; }
            const unsigned start=pos++;
            while (pos<3 && (dirty & (1u<<pos))) ++pos;
            emit(start,pos-start,sets+start);
        }
    }
};
