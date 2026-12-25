#pragma once
// Add-on cars in a race over the local network.
//
// The game tells the other PCs only the number of a car. One that doesn't know the number can't show the car, and would
// give its player another one. So:
//   - what goes out names the stand-in instead, a car that every copy of the game has. Players without this plugin
//     simply see that one.
//   - PCs with the plugin tell each other which car it really is, and what it takes to see, feel and hear it (Exchange.hpp).
//     Nobody gets the add-on itself: nothing of it stays, and only its owner can drive the car.
//   - right before a race starts, each PC puts the real cars back into the list of who drives what.
// The other players need nothing but the plugin, and the race goes on without them having it.

#include "Settings.hpp"

namespace blur {
struct RaceStart;
}

namespace addon {

/// Steps into the game. Returns false when that fails; then add-on cars must not be offered in a LAN race.
bool startLan(const Settings& settings);

/// To be called for every frame of the menus.
void updateLan();

/// Replaces the add-on cars in a message to the other PCs by their stand-ins. Returns whether there was one.
/// The rest of the plugin doesn't need this; the tests do.
bool hideAddOnCars(void* message, int size);

/// Puts the real cars into what the host has sent, as far as they are known here.
void showAddOnCars(blur::RaceStart& start);

} // namespace addon
