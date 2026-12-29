/*
 * Copyright (c) 2020-2023 Studious Pancake
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
#include "payload.hpp"

#include "util.hpp"
#include "rtc_r2p.hpp"
#include "reboot_to_payload.h"
#include "ams_bpc.h"
#include "ini_funcs.hpp"  // Changed from "ini.h"

#include <unistd.h>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <span>

namespace Payload {

    namespace {

        /* Frees the payload buffer (allocated by LoadPayload). */
        void FreePayload() {
            free(g_reboot_payload);
            g_reboot_payload = nullptr;
        }

        void RebootToPayload() {
            /* Try reboot with safe ams bpc api: the payload runs on the next reboot, which the
               caller requests once its SD card is unmounted. */
            Result rc = amsBpcInitialize();
            if (R_SUCCEEDED(rc)) {
                rc = amsBpcSetRebootPayload(g_reboot_payload, IRAM_PAYLOAD_MAX_SIZE);
                amsBpcExit();
            }
            
            /* Fallback to old smc reboot to payload. */
            if (R_FAILED(rc))
                smc_reboot_to_payload();

            /* Handed over (copied by ams, or into IRAM): not needed any more. */
            FreePayload();
        }

        // Refactored to use ini_funcs.cpp methods instead of callback
        HekateConfigList ParseHekateIni(const std::string& iniPath, HekateConfigList& existingConfigs) {
            HekateConfigList newConfigs;
            
            // Use parseSectionsFromIni to get sections in order
            auto sections = ult::parseSectionsFromIni(iniPath);
            
            for (const auto& sectionName : sections) {
                // Ignore pre-config and global config entries (matching original logic)
                if (sectionName.empty() || sectionName == "config") {
                    continue;
                }
                
                // Check if this section already exists in the combined list
                bool found = false;
                for (auto &cfg : existingConfigs) {
                    if (cfg.name == sectionName) {
                        found = true;
                        break;
                    }
                }
                
                // Only add if not already in the list
                if (!found) {
                    // Index is based on the combined list size + 1 (matching original behavior)
                    newConfigs.emplace_back(sectionName, existingConfigs.size() + newConfigs.size() + 1, iniPath);
                }
            }
            
            return newConfigs;
        }

        constexpr char const *const HekatePaths[] = {
            "sdmc:/atmosphere/reboot_payload.bin",
            "sdmc:/bootloader/update.bin",
            "sdmc:/bootloader/payloads/hekate.bin",
            "sdmc:/sept/payload.bin",
        };

        constexpr char const *const PayloadDirs[] = {
            "sdmc:/",
            "sdmc:/bootloader/payloads/",
            "sdmc:/payloads/",
        };

        // Fast insertion sort - much faster than bubble sort for small arrays
        void SortEntries(char entries[][0x100], u32 count) {
            for (u32 i = 1; i < count; i++) {
                char key[0x100];
                __builtin_strcpy(key, entries[i]);
                
                int j = i - 1;
                while (j >= 0 && std::strcmp(entries[j], key) > 0) {
                    __builtin_strcpy(entries[j + 1], entries[j]);
                    j--;
                }
                __builtin_strcpy(entries[j + 1], key);
            }
        }

        bool LoadPayload(const char* path, bool hekate) {
            /* Open payload. */
            auto const file = fopen(path, "r");
            if (file == nullptr)
                return false;

            /* The payload buffer, only while a reboot is set up (144 KB the overlay doesn't hold otherwise). */
            if (!g_reboot_payload)
                g_reboot_payload = static_cast<u8 *>(aligned_alloc(0x1000, IRAM_PAYLOAD_MAX_SIZE));
            bool ok = g_reboot_payload != nullptr;

            if (ok) {
                /* Clear payload buffer, then read payload to it. */
                __builtin_memset(g_reboot_payload, 0xFF, IRAM_PAYLOAD_MAX_SIZE);
                auto const ret = fread(g_reboot_payload, 1, IRAM_PAYLOAD_MAX_SIZE, file);

                /* Verify payload loaded successfully (a read error part way leaves it cut short), and
                   check it has hekate magic if asked. */
                ok = ret != 0 && !ferror(file) &&
                     (!hekate || *(u32 *)(g_reboot_payload + Payload::MagicOffset) == Payload::Magic);
            }

            /* Close file. */
            fclose(file);

            if (!ok)
                FreePayload();
            return ok;
        }

        bool LoadHekatePayload() {
            /* Iterate through the payload dirs */
            for (auto const path : HekatePaths) {
                /* Try loading the payload */
                if (LoadPayload(path, true))
                    return true;
            }

            return false;
        }

    }

    void StageUsbPdTeardown() {
        // Force console to handheld mode policy, which triggers USB-PD CC pin teardown.
        // This signals the dock to cut its 5V rail before spsmShutdown fires the PMIC.
        if (R_SUCCEEDED(ommInitialize())) {
            (void)ommSetOperationModePolicy(OmmOperationModePolicy_Handheld);
            ommExit();
        }
    }

    void RestoreOperationModePolicy() {
        // The system's own policy (it follows the dock) again
        if (R_SUCCEEDED(ommInitialize())) {
            (void)ommSetOperationModePolicy(OmmOperationModePolicy_Auto);
            ommExit();
        }
    }

    HekateConfigList LoadHekateConfigList() {
        HekateConfigList configs;
        auto newConfigs = ParseHekateIni("sdmc:/bootloader/hekate_ipl.ini", configs);
        configs.splice(configs.end(), newConfigs);
        return configs;
    }

    HekateConfigList LoadIniConfigList() {
        HekateConfigList configs;

        if (chdir("sdmc:/bootloader/ini") != 0)
            return configs;

        /* Open ini folder */
        auto const dirp = opendir(".");
        if (dirp == nullptr)
            return configs;

        u32 count = 0;
        char dir_entries[8][0x100];

        /* Get entries */
        while (auto dent = readdir(dirp)) {
            if (dent->d_type != DT_REG)
                continue;

            __builtin_strcpy(dir_entries[count++], dent->d_name);

            if (count == std::size(dir_entries))
                break;
        }

        /* Sort entries if we have more than one */
        if (count > 1) {
            SortEntries(dir_entries, count);
        }

        /* parse config - accumulating into the same list */
        for (auto const &entry : std::span(dir_entries, count)) {
            auto newConfigs = ParseHekateIni(entry, configs);
            configs.splice(configs.end(), newConfigs);
        }

        closedir(dirp);

        chdir("sdmc:/");

        return configs;
    }

    PayloadConfigList LoadPayloadList() {
        PayloadConfigList res;

        /* Iterate through all the payload folders */
        for (const auto& path : PayloadDirs) {

            if (chdir(path) != 0)
                continue;

            /* Open `path` folder */
            auto const dirp = opendir(".");
            if (dirp == nullptr)
                continue;

            /* Get entries */
            while (auto const dent = readdir(dirp)) {
                if (dent->d_type != DT_REG)
                    continue;

                /* Get payloads */
                std::string const name(dent->d_name);
                if (name.size() >= 4 && name.substr(name.size() - 4) == ".bin")
                    res.emplace_back(name.substr(0, name.size() - 4), (path + name));
            }

            closedir(dirp);
        }

        chdir("sdmc:/");

        return res;
    }

    template<typename ConfigureFunction>
    bool Reboot(ConfigureFunction func) {
        /* Load payload. */
        if (!LoadHekatePayload())
            return false;

        /* Get boot storage pointer. */
        auto const storage = reinterpret_cast<BootStorage *>(g_reboot_payload + BootStorageOffset);

        /* Clear boot storage. */
        __builtin_memset(storage, 0, sizeof(BootStorage));

        /* Configure boot storage */
        func(storage);

        /* Reboot */
        RebootToPayload();

        return true;
    }

    bool RebootToHekate() {
        if (util::IsErista()) {
            return Reboot([&] (BootStorage *storage) {
                /* No-Op */
            });
        } else {
            Max77620Rtc::rtc_reboot_reason_t rr {.dec = {
                .reason = Max77620Rtc::REBOOT_REASON_NOP,
            }};
            return Max77620Rtc::Reboot(&rr);
        }
    }

    bool RebootToHekateConfig(HekateConfig const &config, bool const autoboot_list) {
        if (util::IsErista()) {
            return Reboot([&] (BootStorage *storage) {
                /* Force autoboot and set boot id. */
                storage->boot_cfg      = BootCfg_ForceAutoBoot;
                storage->autoboot      = config.index;
                storage->autoboot_list = autoboot_list;
            });
        } else {
            /* The reboot reason has 4 bits for the entry: 16 and up can't be reached. */
            if (config.index > 0xf)
                return false;

            Max77620Rtc::rtc_reboot_reason_t rr {.dec = {
                .reason = Max77620Rtc::REBOOT_REASON_SELF,
                .autoboot_idx = static_cast<u16>(config.index & 0xf),
                .autoboot_list = autoboot_list,
            }};
            return Max77620Rtc::Reboot(&rr);
        }
    }

    bool RebootToHekateUMS(UmsTarget const target) {
        if (util::IsErista()) {
            return Reboot([&] (BootStorage *storage) {
                /* Force boot to menu, target UMS and select target. */
                storage->boot_cfg  = BootCfg_ForceAutoBoot;
                storage->extra_cfg = ExtraCfg_NyxUms;
                storage->autoboot  = 0;
                storage->ums       = target;
            });
        } else {
            Max77620Rtc::rtc_reboot_reason_t rr {.dec = {
                .reason = Max77620Rtc::REBOOT_REASON_UMS,
                .ums_idx = target,
            }};
            return Max77620Rtc::Reboot(&rr);
        }
    }

    bool RebootToHekateMenu() { // CUSTOM MODIFICATION
        if (util::IsErista()) {
            return Reboot([&] (BootStorage *storage) {
                /* Force boot to menu */
                storage->boot_cfg  = BootCfg_ForceAutoBoot;
                storage->autoboot  = 0;
            });
        } else {
            Max77620Rtc::rtc_reboot_reason_t rr {.dec = {
                .reason = Max77620Rtc::REBOOT_REASON_MENU,
            }};
            return Max77620Rtc::Reboot(&rr);
        }
    }

    bool RebootToPayload(PayloadConfig const &config) {
        if (util::IsErista()) {
            /* Load payload. */
            if (!LoadPayload(config.path.c_str(), false))
                return false;

            /* Reboot */
            RebootToPayload();

            return true;
        } else {
            return false;
        }
    }

}