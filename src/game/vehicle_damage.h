#pragma once

namespace vehicle_damage {
// CAutomobile::VehicleDamage. Collision intensity is impulse in 50 Hz
// game units. The converter already accounts for mass in the multiplier.
constexpr float threshold(float mass) { return mass/1500.f*25.f; }
constexpr float healthLoss(float intensity,float mass,float multiplier,
                           bool occupied,bool playerSource,bool strong,
                           int model=0,int source=0) {
    if (intensity<=threshold(mass) || multiplier<=0) return 0;
    float loss=(intensity-threshold(mass))*multiplier*.6f;
    if (model==428 && playerSource) loss*=7; // Securicar
    if (model==465 || model==501 || model==564) loss*=30; // RC aircraft and tank
    if (source==432) loss*=15; // Rhino
    if (occupied) return loss/(strong ? 6.f : 2.f);
    if (strong) return loss/12.f;
    return loss/(playerSource ? 1.5f : 4.f);
}

// CDamageManager::ApplyDamage uses the individual strike before health
// modifiers. Sub-threshold contacts do not build up into a damaged panel.
enum class Part { Panel, Door, Hood, Glass };
constexpr float component(float intensity,Part part) {
    const float factor=part==Part::Door ? 3.2f : part==Part::Hood ? 1.4f :
                       part==Part::Glass ? 2.5f*.6f : 2.5f;
    const float amount=intensity*4*factor;
    return amount>150 ? amount : 0;
}

// CBike::DamageKnockOffRider and CEventHandler::ComputeKnockOffBikeResponse.
constexpr float fallDamage(float force,bool player,float weakness=1.f) {
    return force*.05f*(player ? .33f : weakness);
}
}
