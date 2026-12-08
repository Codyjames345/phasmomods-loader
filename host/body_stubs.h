#pragma once

// One detour for every body of a method (contract 2.9, PmHostApi::hook_every_body). The obfuscator
// compiles some methods into many identical bodies (twins), and each body has its own hook chain, so
// a detour must know which body a call came in through to continue on that body's chain. A mod
// cannot have one function per body for every body a future build might make, so the host makes the
// difference: for each body it hooks, it writes a stub of its own as that link's detour. The stub
// puts the link's `original` (the next link of that body's chain, or the body) in a thread-local slot
// and jumps to the shared detour, which reads it back first thing with current(). The stub touches
// no argument register (only RAX and R11, which the Windows x64 calling convention leaves free at a
// function's entry) and not the stack, so the detour receives the call exactly as the game made it.
//
// A stub is never freed: a call may still be passing through one after its link is removed. The
// stub made for a body and a detour is reused when the same pair is hooked again, so hooks::create
// still refuses a detour already on that body.
namespace pm::body_stubs {

// Whether stubs can be made in this process: the thread-local slot was allocated and its storage
// checked. Logged once when they cannot.
bool ready();

// The stub for `detour` on the body `target`, made on first use, whose `original` is null until
// set_original. Null when stubs are not ready or no memory can be had (logged).
void* make(void* target, void* detour);

// Sets what the stub `stub` (from make) hands its detour as `original`. False for anything else.
bool set_original(void* stub, void* original);

// The `original` the stub this thread passed through last put in the slot: what a shared detour
// reads before anything else it does. Null before any stub ran on this thread.
void* current();

}  // namespace pm::body_stubs
