import { deviceId } from "../device_config";

export const FIRMWARE_VERSION_METADATA_PATH = "/espcontrol/version";
export const FIRMWARE_PUBLIC_MANIFEST_BASE = "https://jtenniswood.github.io/espcontrol/firmware/";

export type FirmwareReleaseChannel = "Stable" | "Latest" | "Nightly";

export const firmwareReleaseChannelPaths = [
    "/select/" + encodeURIComponent("Firmware: Release Channel"),
    "/select/firmware__release_channel",
];

export function firmwareChannelLabel(channel: FirmwareReleaseChannel): string {
    return channel === "Latest" ? "Standard" : channel;
}

export function firmwareVersionWithChannel(version: string, channel: FirmwareReleaseChannel, releaseDate = ""): string {
    if (channel === "Nightly" && /^\d{4}-\d{2}-\d{2}$/.test(releaseDate))
        return `Nightly ${releaseDate} (${version})`;
    return firmwareChannelLabel(channel) + " " + version;
}

export const installedFirmwareChannelPath = "/text_sensor/" + encodeURIComponent("Firmware: Installed Release Channel");

export function parseFirmwareReleaseChannel(value: unknown): FirmwareReleaseChannel | null {
    return value === "Stable" || value === "Latest" || value === "Nightly" ? value : null;
}

export function compareFirmwareReleases(from: string, to: string): number | null {
    const pattern = /^v(\d+)\.(\d+)\.(\d+)(?:-(?:beta|nightly)\.(\d+))?$/;
    const a = pattern.exec(from);
    const b = pattern.exec(to);
    if (!a || !b) return null;
    for (let index = 1; index < 4; index++) {
        const difference = Number(b[index]) - Number(a[index]);
        if (difference) return difference;
    }
    return Number(b[4] ?? Infinity) === Number(a[4] ?? Infinity)
        ? 0 : Number(b[4] ?? Infinity) - Number(a[4] ?? Infinity);
}

export function isSpecificFirmwareVersion(this: any, version?: any) {
        version = String(version == null ? "" : version).trim();
        return /^v[0-9]+(\.[0-9]+){2}([-+][0-9A-Za-z.-]+)?$/i.test(version);
    }
export function firmwareVersionFromMetadata(this: any, data?: any) {
        if (!data)
            return "";
        return String(data.firmware_version || data.project_version || data.version || data.current_version || "").trim();
    }
export function firmwareVersionsSame(this: any, a?: any, b?: any) {
        return String(a == null ? "" : a).trim().toLowerCase() ===
            String(b == null ? "" : b).trim().toLowerCase();
    }
export function publicFirmwareManifestUrl(channel?: FirmwareReleaseChannel | null) {
        return FIRMWARE_PUBLIC_MANIFEST_BASE + encodeURIComponent(deviceId) + (channel && channel !== "Latest" ? "/" + channel.toLowerCase() : "") + "/native.json";
    }
export function publicFirmwareVersionsUrl(channel?: FirmwareReleaseChannel | null) {
        return FIRMWARE_PUBLIC_MANIFEST_BASE + encodeURIComponent(deviceId) + (channel && channel !== "Latest" ? "/" + channel.toLowerCase() + "/versions.json" : "/native-versions.json");
    }
export function publicFirmwareAssetUrl(this: any, assetPath?: any, baseUrl?: any) {
        assetPath = String(assetPath || "").trim();
        if (!assetPath)
            return "";
        try {
            return new URL(assetPath, baseUrl || publicFirmwareManifestUrl()).href;
        }
        catch (err) {
            if (/^https?:\/\//i.test(assetPath))
                return assetPath;
            return FIRMWARE_PUBLIC_MANIFEST_BASE + encodeURIComponent(deviceId) + "/" + assetPath.replace(/^\/+/, "");
        }
    }
export function firmwareInfoFromPublicManifest(this: any, data?: any, baseUrl?: any) {
        if (!data || typeof data !== "object")
            return null;
        const builds = Array.isArray(data.builds) ? data.builds : [];
        for (const build of builds) {
            const info = firmwareInfoFromPublicVersionEntry(
                { version: data.version, release_date: data.release_date, ota: build?.ota },
                baseUrl || publicFirmwareManifestUrl());
            if (info) return info;
        }
        return null;
    }
export function firmwareInfoFromPublicVersionEntry(this: any, entry?: any, baseUrl?: any) {
        if (!entry || typeof entry !== "object")
            return null;
        var version: any = String(entry.version || entry.latest_version || "").trim();
        if (!isSpecificFirmwareVersion(version))
            return null;
        var ota: any = entry.ota && typeof entry.ota === "object" ? entry.ota : entry;
        var otaPath: any = String(ota.path || entry.ota_path || "").trim();
        var expectedOta: any = deviceId + ".ota.bin";
        if (!otaPath)
            return null;
        var filename: any = otaPath.split("/").pop();
        if (filename !== expectedOta)
            return null;
        return {
            latest_version: version,
            release_date: typeof entry.release_date === "string" ? entry.release_date : "",
            release_url: String(entry.release_url || ota.release_url || "").trim(),
            ota_url: publicFirmwareAssetUrl(otaPath, baseUrl || publicFirmwareVersionsUrl()),
            ota_filename: expectedOta,
            ota_md5: String(ota.md5 || entry.ota_md5 || "").trim(),
        };
    }
export function firmwareInfosFromPublicVersions(this: any, data?: any, baseUrl?: any) {
        if (!data || typeof data !== "object")
            return [];
        var entries: any = Array.isArray(data.versions) ? data.versions : [];
        var seen: any = {};
        var infos: any = [];
        for (var i: any = 0; i < entries.length; i++) {
            var info: any = firmwareInfoFromPublicVersionEntry(entries[i], baseUrl || publicFirmwareVersionsUrl());
            if (!info || seen[info.latest_version.toLowerCase()])
                continue;
            seen[info.latest_version.toLowerCase()] = true;
            infos.push(info);
        }
        return infos;
    }
