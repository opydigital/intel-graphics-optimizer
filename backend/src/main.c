#include "igo.h"
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void igo_wide_to_utf8(const wchar_t *wstr, char *out, size_t out_cap) {
    if (!out || out_cap == 0) return;
    if (!wstr) {
        out[0] = '\0';
        return;
    }
    int n = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, out, (int)out_cap, NULL, NULL);
    if (n <= 0) {
        out[0] = '\0';
    } else {
        out[out_cap - 1] = '\0';
    }
}

void igo_json_print_escaped(FILE *out, const char *s) {
    fputc('"', out);
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            switch (*p) {
                case '"':  fputs("\\\"", out); break;
                case '\\': fputs("\\\\", out); break;
                case '\b': fputs("\\b", out); break;
                case '\f': fputs("\\f", out); break;
                case '\n': fputs("\\n", out); break;
                case '\r': fputs("\\r", out); break;
                case '\t': fputs("\\t", out); break;
                default:
                    if (*p < 0x20) {
                        fprintf(out, "\\u%04x", (unsigned int)*p);
                    } else {
                        fputc(*p, out);
                    }
                    break;
            }
        }
    }
    fputc('"', out);
}

const char *igo_status_str(igo_status_t st) {
    switch (st) {
        case IGO_OK: return "ok";
        case IGO_ERR_ACCESS_DENIED: return "access_denied";
        case IGO_ERR_INVALID_ARG: return "invalid_arg";
        case IGO_ERR_IO: return "io_error";
        case IGO_ERR_NOT_FOUND: return "not_found";
        default: return "win32_error";
    }
}

static void get_default_backup_path(wchar_t *out, size_t cap) {
    wchar_t exe[MAX_PATH * 2];
    DWORD len = GetModuleFileNameW(NULL, exe, (DWORD)(sizeof(exe) / sizeof(exe[0])));
    if (len > 0 && len < MAX_PATH * 2) {
        wchar_t *slash = wcsrchr(exe, L'\\');
        if (slash) {
            *(slash + 1) = L'\0';
            _snwprintf(out, cap, L"%lsigo-backend-backup.ini", exe);
            return;
        }
    }
    wcsncpy(out, L"igo-backend-backup.ini", cap - 1);
    out[cap - 1] = L'\0';
}

static void print_help(void) {
    printf(
        "Intel Graphics Optimizer - Native C Backend (Win32 CLI)\n"
        "Uso: igo_backend.exe <comando> [opcoes]\n\n"
        "Comandos:\n"
        "  status [--json]                     Exibe diagnostico completo (CPU, GPU, IGCL, energia, registro, shaders, HVCI)\n"
        "  apply [--json] [--dry-run]          Aplica otimizacoes AC/registro (preserva bateria e seguranca)\n"
        "        [--games-dir <pasta>]         Pasta adicional de jogos para GpuPreference=2\n"
        "        [--backup <arquivo.ini>]      Caminho customizado do arquivo de backup\n"
        "  restore [--json] [--backup <arq>]   Restaura configuracoes a partir do backup\n"
        "  clear-shaders [--json] [--dry-run]  Limpa Intel\\ShaderCache e D3DSCache\n"
        "  deploy-dxvk <pasta_jogo> [--json]   Grava dxvk.conf otimizado para Intel UHD 64 EUs\n"
        "  boost-process <pid_ou_exe> [--json] Define prioridade ALTA para manter thread nos P-cores\n"
        "  --help, -h                          Exibe esta ajuda\n"
    );
}

static void print_error(bool json, igo_status_t st, const char *msg) {
    if (json) {
        printf("{\"ok\":false,\"error\":");
        igo_json_print_escaped(stdout, igo_status_str(st));
        printf(",\"message\":");
        igo_json_print_escaped(stdout, msg);
        printf("}\n");
    } else {
        fprintf(stderr, "Erro (%s): %s\n", igo_status_str(st), msg);
    }
}

static int cmd_status(bool json) {
    igo_sysinfo_t sys;
    igo_igcl_info_t igcl;
    igo_power_state_t pwr;
    igo_reg_state_t reg;
    igo_shader_stats_t sh;

    igo_get_sysinfo(&sys);
    igo_igcl_probe(&igcl);
    igo_power_read(&pwr);
    igo_reg_read_state(&reg);
    igo_shader_get_stats(&sh);

    if (json) {
        printf("{\n");
        printf("  \"ok\": true,\n");
        printf("  \"system\": {\n");
        printf("    \"cpu\": "); igo_json_print_escaped(stdout, sys.cpu_name); printf(",\n");
        printf("    \"gpu\": "); igo_json_print_escaped(stdout, sys.gpu_desc); printf(",\n");
        printf("    \"driver_version\": "); igo_json_print_escaped(stdout, sys.gpu_driver_version); printf(",\n");
        printf("    \"driver_date\": "); igo_json_print_escaped(stdout, sys.gpu_driver_date); printf(",\n");
        printf("    \"ram_total_mb\": %llu,\n", (unsigned long long)sys.ram_total_mb);
        printf("    \"ram_avail_mb\": %llu,\n", (unsigned long long)sys.ram_avail_mb);
        printf("    \"is_admin\": %s\n", sys.is_admin ? "true" : "false");
        printf("  },\n");
        printf("  \"security\": {\"hvci_enabled\": %s},\n", sys.hvci_enabled ? "true" : "false");
        printf("  \"igcl\": {\"available\": %s, \"version\": \"%u.%u\", \"adapter_count\": %u, \"supported_3d_features\": %u},\n",
               igcl.available ? "true" : "false", igcl.version_major, igcl.version_minor,
               igcl.adapter_count, igcl.supported_3d_features);
        printf("  \"power\": {\"intel_gfx_ac\": %u, \"intel_gfx_dc\": %u, \"pcie_aspm_ac\": %u, \"pcie_aspm_dc\": %u},\n",
               pwr.intel_gfx_ac, pwr.intel_gfx_dc, pwr.pcie_aspm_ac, pwr.pcie_aspm_dc);
        printf("  \"registry\": {\n");
        printf("    \"swap_effect_upgrade\": %s,\n", reg.swap_effect_upgrade ? "true" : "false");
        printf("    \"registered_exes\": %u,\n", reg.registered_exes);
        printf("    \"game_dvr_enabled\": %s,\n", reg.game_dvr_enabled ? "true" : "false");
        printf("    \"app_capture_enabled\": %s,\n", reg.app_capture_enabled ? "true" : "false");
        printf("    \"allow_auto_game_mode\": %s,\n", reg.allow_auto_game_mode ? "true" : "false");
        printf("    \"auto_game_mode_enabled\": %s,\n", reg.auto_game_mode_enabled ? "true" : "false");
        printf("    \"mmcss_gpu_priority\": %u,\n", reg.mmcss_gpu_priority);
        printf("    \"mmcss_priority\": %u,\n", reg.mmcss_priority);
        printf("    \"mmcss_scheduling\": "); igo_json_print_escaped(stdout, reg.mmcss_scheduling); printf(",\n");
        printf("    \"mmcss_sfio\": "); igo_json_print_escaped(stdout, reg.mmcss_sfio); printf(",\n");
        printf("    \"system_responsiveness\": %u,\n", reg.system_responsiveness);
        printf("    \"enable_transparency\": %s,\n", reg.enable_transparency ? "true" : "false");
        printf("    \"taskbar_animations\": %s,\n", reg.taskbar_animations ? "true" : "false");
        printf("    \"enable_aero_peek\": %s,\n", reg.enable_aero_peek ? "true" : "false");
        printf("    \"uwp_bg_disabled\": %s\n", reg.uwp_bg_disabled ? "true" : "false");
        printf("  },\n");
        printf("  \"shaders\": {\"intel_files\": %u, \"intel_bytes\": %llu, \"d3d_files\": %u, \"d3d_bytes\": %llu}\n",
               sh.intel_files, (unsigned long long)sh.intel_bytes, sh.d3d_files, (unsigned long long)sh.d3d_bytes);
        printf("}\n");
    } else {
        printf("=== Intel Graphics Optimizer (C Backend) ===\n");
        printf("CPU: %s | Admin: %s\n", sys.cpu_name, sys.is_admin ? "Sim" : "Nao");
        printf("GPU: %s (Driver %s, %s)\n", sys.gpu_desc, sys.gpu_driver_version, sys.gpu_driver_date);
        printf("RAM: %llu MB livre / %llu MB total | HVCI: %s\n",
               (unsigned long long)sys.ram_avail_mb, (unsigned long long)sys.ram_total_mb,
               sys.hvci_enabled ? "Ativo (intacto)" : "Desativado");
        printf("IGCL: %s (v%u.%u, adapters=%u, 3d_features=%u)\n",
               igcl.available ? "Disponivel" : "Indisponivel",
               igcl.version_major, igcl.version_minor, igcl.adapter_count, igcl.supported_3d_features);
        printf("Energia: IntelGfx AC=%u DC=%u | PCIe ASPM AC=%u DC=%u\n",
               pwr.intel_gfx_ac, pwr.intel_gfx_dc, pwr.pcie_aspm_ac, pwr.pcie_aspm_dc);
        printf("Registro: SwapEffectUpgrade=%d, Exes=%u, GameDVR=%d, GameMode=%d, SysResp=%u, Transparencia=%d, UwpBgOff=%d\n",
               reg.swap_effect_upgrade, reg.registered_exes, reg.game_dvr_enabled,
               reg.auto_game_mode_enabled, reg.system_responsiveness, reg.enable_transparency, reg.uwp_bg_disabled);
        printf("ShaderCache: Intel=%u arquivos (%.2f MB) | D3D=%u arquivos (%.2f MB)\n",
               sh.intel_files, (double)sh.intel_bytes / (1024.0 * 1024.0),
               sh.d3d_files, (double)sh.d3d_bytes / (1024.0 * 1024.0));
    }
    return 0;
}

int main(void) {
    SetConsoleOutputCP(CP_UTF8);

    int wargc = 0;
    wchar_t **wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    if (!wargv || wargc < 2) {
        print_help();
        if (wargv) LocalFree(wargv);
        return (wargc == 1) ? 0 : 1;
    }

    const wchar_t *cmd = wargv[1];
    bool json = false;
    bool dry_run = false;
    const wchar_t *extra_games_dir = NULL;
    const wchar_t *custom_backup = NULL;
    const wchar_t *positional = NULL;

    for (int i = 2; i < wargc; i++) {
        if (wcscmp(wargv[i], L"--json") == 0) {
            json = true;
        } else if (wcscmp(wargv[i], L"--dry-run") == 0) {
            dry_run = true;
        } else if (wcscmp(wargv[i], L"--games-dir") == 0 && i + 1 < wargc) {
            extra_games_dir = wargv[++i];
        } else if (wcscmp(wargv[i], L"--backup") == 0 && i + 1 < wargc) {
            custom_backup = wargv[++i];
        } else if (wargv[i][0] != L'-' && !positional) {
            positional = wargv[i];
        }
    }

    int exit_code = 0;

    if (wcscmp(cmd, L"--help") == 0 || wcscmp(cmd, L"-h") == 0) {
        print_help();
    } else if (wcscmp(cmd, L"status") == 0) {
        exit_code = cmd_status(json);
    } else if (wcscmp(cmd, L"apply") == 0) {
        wchar_t backup_path[MAX_PATH * 2];
        if (custom_backup) {
            wcsncpy(backup_path, custom_backup, (sizeof(backup_path) / sizeof(backup_path[0])) - 1);
            backup_path[(sizeof(backup_path) / sizeof(backup_path[0])) - 1] = L'\0';
        } else {
            get_default_backup_path(backup_path, sizeof(backup_path) / sizeof(backup_path[0]));
        }

        const wchar_t *dirs[3] = {L"D:\\SteamLibrary\\steamapps\\common", L"D:\\Games", extra_games_dir};
        size_t dir_count = extra_games_dir ? 3 : 2;
        bool backup_created = false;
        uint32_t exes = 0;

        if (!dry_run) {
            if (!igo_is_admin()) {
                print_error(json, IGO_ERR_ACCESS_DENIED, "Privilegios de Administrador necessarios para apply.");
                LocalFree(wargv);
                return 1;
            }
            igo_status_t st = igo_backup_create_if_missing(backup_path, &backup_created);
            if (st != IGO_OK) {
                print_error(json, st, "Falha ao criar backup.");
                LocalFree(wargv);
                return 1;
            }
            st = igo_power_apply_ac(2, 0);
            if (st != IGO_OK) {
                print_error(json, st, "Falha ao aplicar politicas de energia AC.");
                LocalFree(wargv);
                return 1;
            }
        }

        igo_status_t st = igo_reg_apply_all(dirs, dir_count, dry_run, &exes);
        if (st != IGO_OK) {
            print_error(json, st, "Falha ao aplicar otimizacoes de registro.");
            LocalFree(wargv);
            return 1;
        }

        if (json) {
            char bk_utf8[MAX_PATH * 3];
            igo_wide_to_utf8(backup_path, bk_utf8, sizeof(bk_utf8));
            printf("{\"ok\":true,\"dry_run\":%s,\"backup_created\":%s,\"backup_path\":",
                   dry_run ? "true" : "false", backup_created ? "true" : "false");
            igo_json_print_escaped(stdout, bk_utf8);
            printf(",\"registered_exes\":%u,\"security_intact\":true}\n", exes);
        } else {
            printf("Otimizacoes %s com sucesso (%u executaveis encontrados).\n",
                   dry_run ? "simuladas (dry-run)" : "aplicadas", exes);
        }
    } else if (wcscmp(cmd, L"restore") == 0) {
        if (!igo_is_admin()) {
            print_error(json, IGO_ERR_ACCESS_DENIED, "Privilegios de Administrador necessarios para restore.");
            LocalFree(wargv);
            return 1;
        }
        wchar_t backup_path[MAX_PATH * 2];
        if (custom_backup) {
            wcsncpy(backup_path, custom_backup, (sizeof(backup_path) / sizeof(backup_path[0])) - 1);
            backup_path[(sizeof(backup_path) / sizeof(backup_path[0])) - 1] = L'\0';
        } else {
            get_default_backup_path(backup_path, sizeof(backup_path) / sizeof(backup_path[0]));
        }
        igo_status_t st = igo_backup_restore(backup_path);
        if (st != IGO_OK) {
            print_error(json, st, "Falha ao restaurar backup.");
            exit_code = 1;
        } else if (json) {
            printf("{\"ok\":true,\"restored\":true}\n");
        } else {
            printf("Configuracoes restauradas com sucesso.\n");
        }
    } else if (wcscmp(cmd, L"clear-shaders") == 0) {
        igo_shader_clear_result_t res;
        igo_status_t st = igo_shader_clear(dry_run, &res);
        if (st != IGO_OK) {
            print_error(json, st, "Falha ao limpar cache de shaders.");
            exit_code = 1;
        } else if (json) {
            printf("{\"ok\":true,\"dry_run\":%s,\"removed_files\":%u,\"skipped_files\":%u,\"freed_bytes\":%llu}\n",
                   dry_run ? "true" : "false", res.removed_files, res.skipped_files,
                   (unsigned long long)res.freed_bytes);
        } else {
            printf("Cache (%s): %u arquivos (%.2f MB), %u ignorados.\n",
                   dry_run ? "dry-run" : "limpo", res.removed_files,
                   (double)res.freed_bytes / (1024.0 * 1024.0), res.skipped_files);
        }
    } else if (wcscmp(cmd, L"deploy-dxvk") == 0) {
        if (!positional) {
            print_error(json, IGO_ERR_INVALID_ARG, "Informe a pasta do jogo: deploy-dxvk <pasta_jogo>");
            exit_code = 1;
        } else {
            igo_status_t st = igo_deploy_dxvk_conf(positional);
            if (st != IGO_OK) {
                print_error(json, st, "Falha ao gravar dxvk.conf.");
                exit_code = 1;
            } else if (json) {
                char dir_utf8[MAX_PATH * 3];
                igo_wide_to_utf8(positional, dir_utf8, sizeof(dir_utf8));
                printf("{\"ok\":true,\"target_dir\":");
                igo_json_print_escaped(stdout, dir_utf8);
                printf(",\"file\":\"dxvk.conf\"}\n");
            } else {
                printf("dxvk.conf gravado com sucesso.\n");
            }
        }
    } else if (wcscmp(cmd, L"boost-process") == 0) {
        if (!positional) {
            print_error(json, IGO_ERR_INVALID_ARG, "Informe o PID ou nome do exe: boost-process <pid_ou_exe>");
            exit_code = 1;
        } else {
            uint32_t count = 0;
            igo_status_t st = igo_boost_process(positional, &count);
            if (st != IGO_OK) {
                print_error(json, st, "Nenhum processo atualizado.");
                exit_code = 1;
            } else if (json) {
                char tgt_utf8[256];
                igo_wide_to_utf8(positional, tgt_utf8, sizeof(tgt_utf8));
                printf("{\"ok\":true,\"target\":");
                igo_json_print_escaped(stdout, tgt_utf8);
                printf(",\"boosted_count\":%u,\"priority\":\"HIGH_PRIORITY_CLASS\"}\n", count);
            } else {
                printf("Prioridade ALTA aplicada a %u processo(s).\n", count);
            }
        }
    } else {
        print_error(json, IGO_ERR_INVALID_ARG, "Comando desconhecido. Use --help.");
        exit_code = 1;
    }

    LocalFree(wargv);
    return exit_code;
}
