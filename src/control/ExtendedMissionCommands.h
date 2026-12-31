// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

int executeExtendedMissionCommand(CRunningScript& vm, uint16_t command,
    bool inverted, std::string& error) {
    static constexpr std::array<uint16_t,14> vcsRoutes{
        0x0164, 0x01C5, 0x0319, 0x0357, 0x0364, 0x0399, 0x0442, 0x048A,
        0x04B6, 0x04B7, 0x04C2, 0x0542, 0x0543, 0x0557};
    const bool supported = std::find(vcsRoutes.begin(), vcsRoutes.end(), command) != vcsRoutes.end();
    if (!supported) return 0;
    if (!vm.environment) {
        error = "Extended mission command requires the live world.";
        return -1;
    }
    auto& world = *vm.environment;
    const auto* definition = ScriptCommands::Find(command, vm.vcsOpcodePlatform);
    if (!definition || definition->parameters < 0 ||
        definition->parameters > 6) {
        error = "Extended mission command has an invalid native operand count.";
        return -1;
    }
    std::array<Operand,6> values{};
    const size_t count = size_t(definition->parameters);
    for (size_t index = 0; index < count; ++index) {
        if (!readOperand(vm, values[index])) {
            error = "Extended mission command has a truncated typed operand.";
            return -1;
        }
    }
    const auto real = [&](size_t index) { return operandFloat(values[index]); };
    const auto condition = [&](bool matches) {
        updateScmCondition(vm, matches, inverted);
        return 1;
    };
    if (command == 0x0364) {
        for (size_t index = 0; index < 4; ++index) {
            if (!std::isfinite(real(index))) {
                error = "Mission taxi restart destination must be finite.";
                return -1;
            }
        }
        world.restartMissionTaxiDestination = {real(0), real(1), real(2), real(3)};
        world.restartMissionTaxiDestinationSet = true;
        return 1;
    }
    if (command == 0x0319) {
        if (values[0].bits != 0) {
            error = "Drive-by permission requires player zero.";
            return -1;
        }
        world.playerCanDoDriveBy = values[1].bits != 0;
        return 1;
    }
    if (command == 0x0442 && values[0].bits == 0) {
        world.playerSeatedDriveByEnabled = (values[1].bits & 1) != 0;
        return 1;
    }
    if ((command == 0x04B6 || command == 0x04B7) && values[0].bits == 0) {
        auto& navigation = world.playerNavigation;
        if (command == 0x04B6) navigation.alternateObstructionHandling = values[1].bits != 0;
        else navigation.localAvoidanceSolver = values[1].bits != 0;
        return 1;
    }
    if (command == 0x0399 || command == 0x0442 || command == 0x04B6 || command == 0x04B7 ||
        command == 0x04C2 || command == 0x0542 || command == 0x0543 || command == 0x0557) {
        const auto found = world.missionCharacters.find(values[0].bits);
        if (found == world.missionCharacters.end()) {
            // # Native 0442 explicitly checks GetAt's null result.
            if (command == 0x0442) return 1;
            error = "Mission character behavior references an unknown character.";
            return -1;
        }
        auto& character = found->second;
        if (command == 0x0399) character.behavior.onlyFrontPassenger = values[1].bits != 0;
        if (command == 0x0442) character.behavior.canDoDriveBy = (values[1].bits & 1) != 0;
        if (command == 0x04B6) character.behavior.alternateObstructionHandling = values[1].bits != 0;
        if (command == 0x04B7) character.behavior.localAvoidanceSolver = values[1].bits != 0;
        if (command == 0x04C2) character.behavior.useUncontrolledWeaponDamage = (values[1].bits & 1) != 0;
        if (command == 0x0542) character.behavior.canAttackPlayerWithCops = values[1].bits != 0;
        if (command == 0x0543) character.behavior.allowDuckAgainstArmedTargets = values[1].bits != 0;
        if (command == 0x0557) {
            character.behavior.seekNodesForMission = values[1].bits != 0;
            character.seekRoute.clear();
            character.seekRouteCursor = 0;
            character.seekNode = UINT32_MAX;
            character.seekWaitUntil = 0;
        }
        return 1;
    }
    if (command == 0x0164) {
        const auto phone = world.payphones.find(values[0].bits);
        if (phone == world.payphones.end()) {
            error = "TURN_PHONE_OFF references an unknown payphone.";
            return -1;
        }
        phone->second.enabled = false;
        return 1;
    }
    if (command == 0x01C5) {
        if (values[0].bits != 0) {
            error = "IS_PLAYER_IN_TAXI requires player zero.";
            return -1;
        }
        if (!world.inVehicle || world.playerVehicleTransition) return condition(false);
        if (!world.vehicleIsTaxi) {
            error = "Taxi query requires native vehicle model classification.";
            return -1;
        }
        return condition(world.vehicleIsTaxi(world.occupiedMissionVehicle));
    }
    if (command == 0x0357) {
        world.playerInStadium = values[0].bits != 0;
        return 1;
    }
    world.empireHudRequested = false;
    return 1;
}
