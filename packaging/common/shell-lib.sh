zalos_banner() {
    echo "=========================================================="
}

zalos_version() {
    grep -m1 'project(zalos VERSION' "${WORKSPACE_DIR}/CMakeLists.txt" | sed -E 's/.*VERSION ([0-9.]+).*/\1/'
}

zalos_mem_mib() {
    local mem_kib mem_mib=0 cg_raw="" cg_mib
    mem_kib="$(awk '/^MemTotal:/ {print $2; exit}' /proc/meminfo 2>/dev/null || true)"
    if [[ "${mem_kib}" =~ ^[0-9]+$ ]] && [ "${mem_kib}" -gt 0 ]; then
        mem_mib=$(( mem_kib / 1024 ))
    fi
    if [ -r /sys/fs/cgroup/memory.max ]; then
        cg_raw="$(cat /sys/fs/cgroup/memory.max 2>/dev/null || true)"
    elif [ -r /sys/fs/cgroup/memory/memory.limit_in_bytes ]; then
        cg_raw="$(cat /sys/fs/cgroup/memory/memory.limit_in_bytes 2>/dev/null || true)"
    fi
    if [[ "${cg_raw}" =~ ^[0-9]+$ ]] && [ "${cg_raw}" -gt 0 ] && [ "${cg_raw}" -lt 1125899906842624 ]; then
        cg_mib=$(( cg_raw / 1048576 ))
        if [ "${cg_mib}" -gt 0 ] && { [ "${mem_mib}" -eq 0 ] || [ "${cg_mib}" -lt "${mem_mib}" ]; }; then
            mem_mib="${cg_mib}"
        fi
    fi
    echo "${mem_mib}"
}

zalos_low_mem() {
    local mem_mib
    mem_mib="$(zalos_mem_mib)"
    [ "${mem_mib}" -gt 0 ] && [ "${mem_mib}" -lt 16384 ]
}

zalos_unity_batch_size() {
    if [ -n "${ZALOS_UNITY_BATCH_SIZE:-}" ]; then
        UNITY_BATCH_SIZE="${ZALOS_UNITY_BATCH_SIZE}"
    elif zalos_low_mem; then
        UNITY_BATCH_SIZE=4
    else
        UNITY_BATCH_SIZE=8
    fi
}

zalos_build_jobs() {
    local mem_mib mem_jobs per_job_mib=2560
    if [ -n "${ZALOS_BUILD_JOBS:-}" ]; then
        BUILD_JOBS="${ZALOS_BUILD_JOBS}"
        return
    fi
    BUILD_JOBS="$(nproc)"
    if [ "${ZALOS_EMULATED:-0}" = "1" ] && [ "${BUILD_JOBS}" -gt 5 ]; then
        BUILD_JOBS=5
    fi
    mem_mib="$(zalos_mem_mib)"
    if [ "${mem_mib}" -gt 0 ]; then
        if zalos_low_mem; then
            per_job_mib=1536
        fi
        mem_jobs=$(( (mem_mib - 1024) / per_job_mib ))
        if [ "${mem_jobs}" -lt 1 ]; then
            mem_jobs=1
        fi
        if [ "${BUILD_JOBS}" -gt "${mem_jobs}" ]; then
            BUILD_JOBS="${mem_jobs}"
        fi
    fi
}

zalos_pack_threads() {
    local mem_mib max_t
    PACK_THREADS="${BUILD_JOBS:-$(nproc)}"
    mem_mib="$(zalos_mem_mib)"
    if [ "${mem_mib}" -gt 0 ]; then
        max_t=$(( (mem_mib - 1024) / 1024 ))
        if [ "${max_t}" -lt 1 ]; then
            max_t=1
        fi
        if zalos_low_mem && [ "${max_t}" -gt 2 ]; then
            max_t=2
        fi
        if [ "${PACK_THREADS}" -gt "${max_t}" ]; then
            PACK_THREADS="${max_t}"
        fi
    fi
}
