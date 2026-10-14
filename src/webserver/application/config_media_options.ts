import { additionalSupportingMode, normalizeSupportingInformation, preserveAdditionalSupportingInformation } from "./card_supporting_information";
import { normalizeMediaControlTabs } from "../model/media_control_tabs";
import type { DeviceConfig } from "../state/types";
import { setCardBackgroundAssetId } from "../model/card";
import {
    configOptionEnabled,
    configOptionValue,
    preserveCardColorOptions,
    setConfigOption,
    setConfigOptionValue,
} from "../model/config_primitives";
import { cardContractCard } from "../generated/card_contract";
import {
    MEDIA_COVER_ART_DETAILS_OPTION,
    MEDIA_COVER_ART_SECONDARY_ENTITY_OPTION,
    MEDIA_LABEL_DISPLAY_OPTION,
    MEDIA_NUMBER_DISPLAY_OPTION,
    MEDIA_PLAYLIST_CONTENT_ID_OPTION,
    MEDIA_PLAYLIST_CONTENT_TYPE_OPTION,
    MEDIA_PLAYLIST_PLAYER_SOURCE_OPTION,
    MEDIA_PLAYLIST_PLAYER_LABEL_OPTION,
    MEDIA_SPEAKER_GROUP_ENTITY_OPTION,
    MEDIA_CONTROL_TABS_OPTION,
    MEDIA_POWER_ENTITY_OPTION,
    MEDIA_VOLUME_MAX_OPTION,
    cardContractOptionDefaultValue,
    cardContractOptionSpec,
    copyCardBackgroundOptions,
    copyLargeNumbersOption,
} from "./config_option_core";
function titleFromMediaIdentifier(value: string): string {
    return value.replace(/_/g, " ").trim().replace(/\s+/g, " ")
        .replace(/(^|[\s-])(\p{L})(\p{L}*)/gu, (_word, separator, initial, tail) =>
            separator + initial.toUpperCase() + tail.toLowerCase());
}

export function createConfigMediaOptionsFeature(
    deviceProfile: Pick<DeviceConfig, "disabledCardTypes">,
) {
    function mediaBehaviorSpec(this: any) {
        var card: any = cardContractCard("media");
        return card && card.behavior && card.behavior.media || {};
    }
    function mediaCoverArtCardsSupported(this: any) {
        var disabled: readonly string[] = deviceProfile.disabledCardTypes || [];
        return disabled.indexOf("media_cover_art") === -1;
    }
    function mediaModeOptionValues(this: any) {
        var spec: any = cardContractOptionSpec("media", "media_mode");
        var values: any = spec && spec.values ? spec.values.slice() :
            ["control_modal", "cover_art", "speaker_group", "play_pause", "previous", "next", "volume", "position", "now_playing", "playlist"];
        return mediaCoverArtCardsSupported() ? values : values.filter(function (this: any, value?: any) {
            return value !== "cover_art";
        });
    }
    function mediaDefaultMode(this: any) {
        return mediaBehaviorSpec().defaultMode || "play_pause";
    }
    function mediaEditorMode(this: any, value?: any) {
        value = String(value || "");
        var legacy: any = mediaBehaviorSpec().legacyModes || {};
        value = legacy[value] || value;
        return mediaModeOptionValues().indexOf(value) >= 0 ? value : mediaDefaultMode();
    }
    function mediaEditorValidMode(this: any, value?: any) {
        return mediaEditorMode(value);
    }
    function mediaNowPlayingControlValues(this: any) {
        var spec: any = cardContractOptionSpec("media", "media_now_playing_controls");
        return spec && spec.values ? spec.values.slice() : ["", "progress", "play_pause"];
    }
    function mediaNowPlayingControls(this: any, button?: any) {
        if (!button || button.sensor !== "now_playing")
            return "";
        return mediaNowPlayingControlValues().indexOf(button.precision || "") >= 0 ? button.precision : "";
    }
    function mediaStateDisplayModeSupported(this: any, mode?: any) {
        var modes: any = mediaBehaviorSpec().stateDisplayModes || ["play_pause", "position"];
        return modes.indexOf(mediaEditorMode(mode)) >= 0;
    }
    const mediaPlaylistSourceDefinitions: any = [
        { value: "spotify", label: "Spotify", prefix: "spotify" },
        { value: "apple_music", label: "Apple Music", prefix: "apple_music" },
        { value: "youtube_music", label: "YouTube Music", prefix: "youtube_music" },
        { value: "plex", label: "Plex", prefix: "plex" },
        { value: "jellyfin", label: "Jellyfin", prefix: "jellyfin" },
        { value: "media_source", label: "Home Assistant Media Source", prefix: "media-source" },
        { value: "url", label: "Web URL", prefix: "" },
        { value: "__custom", label: "Custom / full URI", prefix: "" },
    ];
    function mediaPlaylistSourceOptions(this: any) {
        return mediaPlaylistSourceDefinitions.map(function (source?: any) { return [source.value, source.label]; });
    }
    function mediaPlaylistSourceDefinition(this: any, value?: any) {
        value = String(value || "");
        for (var i: any = 0; i < mediaPlaylistSourceDefinitions.length; i++) {
            if (mediaPlaylistSourceDefinitions[i].value === value)
                return mediaPlaylistSourceDefinitions[i];
        }
        return mediaPlaylistSourceDefinitions[0];
    }
    function mediaPlaylistContentIdPlaceholder(this: any, source?: any, contentType?: any) {
        source = String(source || "spotify");
        contentType = String(contentType || "playlist");
        if (source === "spotify") return "e.g. 1LG2Lnt9EDQS1DqoE8E2uO";
        if (source === "media_source") return "e.g. music/morning-mix";
        if (source === "url") return "e.g. https://example.com/music/stream.mp3";
        if (source === "__custom") return "e.g. spotify:" + contentType + ":1LG2Lnt9EDQS1DqoE8E2uO";
        return "Enter the " + contentType + " ID";
    }
    function parseMediaPlaylistContentId(this: any, value?: any, contentType?: any) {
        value = String(value || "").trim();
        contentType = String(contentType || "playlist").trim() || "playlist";
        if (!value) return { source: "spotify", id: "" };
        if (/^https?:\/\//i.test(value)) return { source: "url", id: value };
        var spotifyMatch: any = value.match(/^spotify:([^:]+):(.+)$/i);
        if (spotifyMatch) return { source: "spotify", contentType: spotifyMatch[1], id: spotifyMatch[2] };
        var mediaSourceMatch: any = value.match(/^media-source:\/\/(.+)$/i);
        if (mediaSourceMatch) return { source: "media_source", id: mediaSourceMatch[1] };
        var colonMatch: any = value.match(/^([a-z][a-z0-9_-]*):([^:]+):(.+)$/i);
        if (colonMatch) {
            var prefix: any = colonMatch[1].toLowerCase();
            for (var i: any = 0; i < mediaPlaylistSourceDefinitions.length; i++) {
                var source: any = mediaPlaylistSourceDefinitions[i];
                if (source.prefix && source.prefix.toLowerCase() === prefix)
                    return { source: source.value, contentType: colonMatch[2], id: colonMatch[3] };
            }
        }
        return { source: "__custom", id: value };
    }
    function buildMediaPlaylistContentId(this: any, source?: any, contentType?: any, id?: any) {
        source = String(source || "spotify");
        contentType = String(contentType || "playlist").trim() || "playlist";
        id = String(id || "").trim();
        if (!id) return "";
        if (source === "__custom" || source === "url") return id;
        if (source === "media_source") return "media-source://" + id.replace(/^\/+/, "");
        var definition: any = mediaPlaylistSourceDefinition(source);
        return definition.prefix + ":" + contentType + ":" + id;
    }
    function mediaPlaylistContentTypeOptions(this: any) {
        return [["playlist", "Playlist"], ["music", "Music"], ["album", "Album"],
            ["artist", "Artist"], ["track", "Track"], ["channel", "Channel"],
            ["episode", "Episode"], ["podcast", "Podcast"], ["tvshow", "TV Show"],
            ["video", "Video"], ["movie", "Movie"], ["app", "App"], ["url", "URL"],
            ["__custom", "Custom"]];
    }
    function mediaPlaylistContentTypeKnown(this: any, value?: any) {
        return mediaPlaylistContentTypeOptions().some(function (option?: any) { return option[0] === value; });
    }
    // ── Media Card Options ─────────────────────────────────────────────
    function normalizeMediaVolumeMax(this: any, value?: any) {
        value = String(value || "").trim();
        var spec: any = cardContractOptionSpec("media", MEDIA_VOLUME_MAX_OPTION) || {};
        var fallback: any = cardContractOptionDefaultValue("media", MEDIA_VOLUME_MAX_OPTION, "100");
        if (!value)
            return fallback;
        var parsed: any = parseInt(value, 10);
        if (!isFinite(parsed))
            return fallback;
        if (typeof spec.min === "number" && parsed < spec.min)
            parsed = spec.min;
        if (typeof spec.max === "number" && parsed > spec.max)
            parsed = spec.max;
        return String(parsed);
    }
    function mediaControlTabDefinitions() {
        return [
            { value: "controls", label: "Controls" },
            { value: "progress", label: "Track Position" },
            { value: "volume", label: "Volume" },
            { value: "speakers", label: "Speakers" },
            { value: "power", label: "Power" },
        ];
    }
    function mediaControlTabs(b: any) {
        return normalizeMediaControlTabs(configOptionValue(b && b.options, MEDIA_CONTROL_TABS_OPTION), !!mediaPowerEntity(b));
    }
    function normalizeMediaModalOptions(out: string, options: string) {
        var powerEntity: any = mediaPowerEntity({ options });
        if (powerEntity) out = setConfigOptionValue(out, MEDIA_POWER_ENTITY_OPTION, powerEntity);
        var tabs: any = normalizeMediaControlTabs(configOptionValue(options, MEDIA_CONTROL_TABS_OPTION), !!powerEntity).join("|");
        if (tabs !== normalizeMediaControlTabs("", !!powerEntity).join("|")) out = setConfigOptionValue(out, MEDIA_CONTROL_TABS_OPTION, tabs);
        return out;
    }
    function setMediaControlTabs(b: any, tabs: string[]) {
        b.options = setConfigOptionValue(b.options, MEDIA_CONTROL_TABS_OPTION, tabs.join("|"));
        b.options = normalizeMediaOptions(b.options, b.sensor, b);
        return b.options;
    }
    function normalizeMediaOptions(this: any, options?: any, mode?: any, card?: any) {
        mode = mediaEditorMode(mode);
        if (mode === "cover_art" && card) setCardBackgroundAssetId(card, "");
        function withBackground(this: any, out?: any) {
            return copyCardBackgroundOptions(out, options, { type: "media" });
        }
        if (mode === "control_modal") {
            var controlOut: any = normalizeMediaModalOptions(normalizeSupportingInformation("media", options), options);
            var controlGroupEntity: any = normalizeMediaSpeakerGroupEntity(configOptionValue(options, MEDIA_SPEAKER_GROUP_ENTITY_OPTION));
            if (controlGroupEntity) {
                controlOut = setConfigOptionValue(controlOut, MEDIA_SPEAKER_GROUP_ENTITY_OPTION, controlGroupEntity);
            }
            var labelMode: any = normalizeMediaLabelDisplayMode(configOptionValue(options, MEDIA_LABEL_DISPLAY_OPTION));
            var numberMode: any = normalizeMediaNumberDisplayMode(configOptionValue(options, MEDIA_NUMBER_DISPLAY_OPTION));
            if (labelMode !== "status") {
                controlOut = setConfigOptionValue(controlOut, MEDIA_LABEL_DISPLAY_OPTION, labelMode);
            }
            if (numberMode !== "icon") {
                controlOut = setConfigOptionValue(controlOut, MEDIA_NUMBER_DISPLAY_OPTION, numberMode);
            }
            var controlMaxVolume: any = normalizeMediaVolumeMax(configOptionValue(options, MEDIA_VOLUME_MAX_OPTION));
            if (controlMaxVolume !== cardContractOptionDefaultValue("media", MEDIA_VOLUME_MAX_OPTION, "100")) {
                controlOut = setConfigOptionValue(controlOut, MEDIA_VOLUME_MAX_OPTION, controlMaxVolume);
            }
            return preserveCardColorOptions(options, withBackground(controlOut));
        }
        if (mode === "speaker_group") {
            var groupOut: any = "";
            var groupEntity: any = normalizeMediaSpeakerGroupEntity(configOptionValue(options, MEDIA_SPEAKER_GROUP_ENTITY_OPTION));
            if (groupEntity) {
                groupOut = setConfigOptionValue(groupOut, MEDIA_SPEAKER_GROUP_ENTITY_OPTION, groupEntity);
            }
            var groupMaxVolume: any = normalizeMediaVolumeMax(configOptionValue(options, MEDIA_VOLUME_MAX_OPTION));
            if (groupMaxVolume !== cardContractOptionDefaultValue("media", MEDIA_VOLUME_MAX_OPTION, "100")) {
                groupOut = setConfigOptionValue(groupOut, MEDIA_VOLUME_MAX_OPTION, groupMaxVolume);
            }
            return preserveCardColorOptions(options, withBackground(groupOut));
        }
        if (mode === "playlist") {
            var playlistOut: any = "";
            var contentId: any = configOptionValue(options, MEDIA_PLAYLIST_CONTENT_ID_OPTION).trim();
            if (contentId)
                playlistOut = setConfigOptionValue(playlistOut, MEDIA_PLAYLIST_CONTENT_ID_OPTION, contentId);
            var defaultType: any = cardContractOptionDefaultValue("media", MEDIA_PLAYLIST_CONTENT_TYPE_OPTION, "playlist");
            var contentType: any = configOptionValue(options, MEDIA_PLAYLIST_CONTENT_TYPE_OPTION).trim() || defaultType;
            if (contentType !== defaultType) {
                playlistOut = setConfigOptionValue(playlistOut, MEDIA_PLAYLIST_CONTENT_TYPE_OPTION, contentType);
            }
            var playerSource: any = configOptionValue(options, MEDIA_PLAYLIST_PLAYER_SOURCE_OPTION).trim();
            if (playerSource)
                playlistOut = setConfigOptionValue(playlistOut, MEDIA_PLAYLIST_PLAYER_SOURCE_OPTION, playerSource);
            const playerLabel = playlistPlayerLabel({ options });
            if (playerLabel)
                playlistOut = setConfigOptionValue(playlistOut, MEDIA_PLAYLIST_PLAYER_LABEL_OPTION, playerLabel);
            const normalized = { type: "media", sensor: "playlist", options: playlistOut };
            return preserveCardColorOptions(options, withBackground(preserveAdditionalSupportingInformation(normalized, options)));
        }
        if (mode === "cover_art") {
            var coverArtOut: any = "";
            if (configOptionEnabled(options, MEDIA_COVER_ART_DETAILS_OPTION)) {
                coverArtOut = setConfigOption(coverArtOut, MEDIA_COVER_ART_DETAILS_OPTION, true);
            }
            var secondaryEntity: any = configOptionValue(options, MEDIA_COVER_ART_SECONDARY_ENTITY_OPTION).trim();
            if (secondaryEntity) {
                coverArtOut = setConfigOptionValue(coverArtOut, MEDIA_COVER_ART_SECONDARY_ENTITY_OPTION, secondaryEntity);
            }
            var coverArtGroupEntity: any = normalizeMediaSpeakerGroupEntity(configOptionValue(options, MEDIA_SPEAKER_GROUP_ENTITY_OPTION));
            if (coverArtGroupEntity) {
                coverArtOut = setConfigOptionValue(coverArtOut, MEDIA_SPEAKER_GROUP_ENTITY_OPTION, coverArtGroupEntity);
            }
            var coverArtMaxVolume: any = normalizeMediaVolumeMax(configOptionValue(options, MEDIA_VOLUME_MAX_OPTION));
            if (coverArtMaxVolume !== cardContractOptionDefaultValue("media", MEDIA_VOLUME_MAX_OPTION, "100")) {
                coverArtOut = setConfigOptionValue(coverArtOut, MEDIA_VOLUME_MAX_OPTION, coverArtMaxVolume);
            }
            return preserveCardColorOptions(options, normalizeMediaModalOptions(coverArtOut, options));
        }
        if (mode !== "volume" && mode !== "position")
            return preserveCardColorOptions(options, withBackground(""));
        var out: any = "";
        var maxVolume: any = normalizeMediaVolumeMax(configOptionValue(options, MEDIA_VOLUME_MAX_OPTION));
        if (mode === "volume" && maxVolume !== cardContractOptionDefaultValue("media", MEDIA_VOLUME_MAX_OPTION, "100")) {
            out = setConfigOptionValue(out, MEDIA_VOLUME_MAX_OPTION, maxVolume);
        }
        out = copyLargeNumbersOption(out, options);
        return preserveCardColorOptions(options, withBackground(out));
    }
    function mediaCoverArtDetailsEnabled(this: any, b?: any) {
        return !!(b && configOptionEnabled(b.options, MEDIA_COVER_ART_DETAILS_OPTION));
    }
    function setMediaCoverArtDetailsEnabled(this: any, b?: any, enabled?: any) {
        if (!b)
            return "";
        b.options = setConfigOption(b.options, MEDIA_COVER_ART_DETAILS_OPTION, !!enabled);
        b.options = normalizeMediaOptions(b.options, b.sensor, b);
        return b.options;
    }
    function mediaCoverArtSecondaryEntity(this: any, b?: any) {
        return configOptionValue(b && b.options, MEDIA_COVER_ART_SECONDARY_ENTITY_OPTION).trim();
    }
    function setMediaCoverArtSecondaryEntity(this: any, b?: any, entity?: any) {
        if (!b)
            return "";
        b.options = setConfigOptionValue(
            b.options, MEDIA_COVER_ART_SECONDARY_ENTITY_OPTION, String(entity || "").trim());
        b.options = normalizeMediaOptions(b.options, b.sensor, b);
        return b.options;
    }
    function normalizeMediaLabelDisplayMode(this: any, value?: any) {
        value = String(value || "").trim();
        var spec: any = cardContractOptionSpec("media", MEDIA_LABEL_DISPLAY_OPTION);
        var values: any = spec && spec.values ? spec.values : ["label", "status"];
        var fallback: any = cardContractOptionDefaultValue("media", MEDIA_LABEL_DISPLAY_OPTION, "status");
        return values.indexOf(value) >= 0 ? value : fallback;
    }
    function normalizeMediaNumberDisplayMode(this: any, value?: any) {
        value = String(value || "").trim();
        var spec: any = cardContractOptionSpec("media", MEDIA_NUMBER_DISPLAY_OPTION);
        var values: any = spec && spec.values ? spec.values : ["icon", "volume"];
        return values.indexOf(value) >= 0 ? value : "icon";
    }
    function mediaPowerEntity(this: any, b?: any) {
        return String(configOptionValue(b && b.options, MEDIA_POWER_ENTITY_OPTION) || "").trim();
    }
    function setMediaPowerEntity(this: any, b?: any, value?: any) {
        if (!b) return "";
        var previous: string = mediaPowerEntity(b);
        var next: string = String(value || "").trim();
        b.options = setConfigOptionValue(b.options, MEDIA_POWER_ENTITY_OPTION, next);
        if (next && !previous) {
            var tabs: any = mediaControlTabs(b);
            if (tabs.indexOf("power") < 0) tabs.push("power");
            b.options = setConfigOptionValue(b.options, MEDIA_CONTROL_TABS_OPTION, tabs.join("|"));
        }
        b.options = normalizeMediaOptions(b.options, b.sensor, b);
        return b.options;
    }
    function mediaVolumeMax(this: any, b?: any) {
        return normalizeMediaVolumeMax(configOptionValue(b && b.options, MEDIA_VOLUME_MAX_OPTION));
    }
    function normalizeMediaSpeakerGroupEntity(this: any, value?: any) {
        return String(value || "").trim();
    }
    function mediaSpeakerGroupEntity(this: any, b?: any) {
        return normalizeMediaSpeakerGroupEntity(configOptionValue(b && b.options, MEDIA_SPEAKER_GROUP_ENTITY_OPTION));
    }
    function setMediaSpeakerGroupEntity(this: any, b?: any, value?: any) {
        if (!b)
            return "";
        b.options = setConfigOptionValue(b.options, MEDIA_SPEAKER_GROUP_ENTITY_OPTION, normalizeMediaSpeakerGroupEntity(value));
        b.options = normalizeMediaOptions(b.options, b.sensor, b);
        return b.options;
    }
    function setMediaVolumeMax(this: any, b?: any, value?: any) {
        if (!b)
            return "";
        var normalized: any = normalizeMediaVolumeMax(value);
        b.options = setConfigOptionValue(b.options, MEDIA_VOLUME_MAX_OPTION, normalized === "100" ? "" : normalized);
        b.options = normalizeMediaOptions(b.options, b.sensor, b);
        return b.options;
    }
    function mediaLabelDisplayMode(this: any, b?: any) {
        return normalizeMediaLabelDisplayMode(configOptionValue(b && b.options, MEDIA_LABEL_DISPLAY_OPTION));
    }
    function setMediaLabelDisplayMode(this: any, b?: any, mode?: any) {
        if (!b)
            return "";
        var normalized: any = normalizeMediaLabelDisplayMode(mode);
        b.options = setConfigOptionValue(b.options, MEDIA_LABEL_DISPLAY_OPTION, normalized === "status" ? "" : normalized);
        b.options = normalizeMediaOptions(b.options, b.sensor, b);
        return b.options;
    }
    function mediaNumberDisplayMode(this: any, b?: any) {
        return normalizeMediaNumberDisplayMode(configOptionValue(b && b.options, MEDIA_NUMBER_DISPLAY_OPTION));
    }
    function setMediaNumberDisplayMode(this: any, b?: any, mode?: any) {
        if (!b)
            return "";
        var normalized: any = normalizeMediaNumberDisplayMode(mode);
        b.options = setConfigOptionValue(b.options, MEDIA_NUMBER_DISPLAY_OPTION, normalized === "icon" ? "" : normalized);
        b.options = normalizeMediaOptions(b.options, b.sensor, b);
        return b.options;
    }
    function mediaPlaylistContentId(this: any, b?: any) {
        return configOptionValue(b && b.options, MEDIA_PLAYLIST_CONTENT_ID_OPTION);
    }
    function mediaPlaylistContentType(this: any, b?: any) {
        return configOptionValue(b && b.options, MEDIA_PLAYLIST_CONTENT_TYPE_OPTION) ||
            cardContractOptionDefaultValue("media", MEDIA_PLAYLIST_CONTENT_TYPE_OPTION, "playlist");
    }
    function setMediaPlaylistContentId(this: any, b?: any, value?: any) {
        if (!b)
            return "";
        b.options = setConfigOptionValue(b.options, MEDIA_PLAYLIST_CONTENT_ID_OPTION, value || "");
        b.options = normalizeMediaOptions(b.options, b.sensor, b);
        return b.options;
    }
    function setMediaPlaylistContentType(this: any, b?: any, value?: any) {
        if (!b)
            return "";
        var defaultType: any = cardContractOptionDefaultValue("media", MEDIA_PLAYLIST_CONTENT_TYPE_OPTION, "playlist");
        value = String(value || "").trim() || defaultType;
        b.options = setConfigOptionValue(b.options, MEDIA_PLAYLIST_CONTENT_TYPE_OPTION, value === defaultType ? "" : value);
        b.options = normalizeMediaOptions(b.options, b.sensor, b);
        return b.options;
    }
    function playlistPlayerLabel(b: { options?: string }): string {
        return configOptionValue(b.options, MEDIA_PLAYLIST_PLAYER_LABEL_OPTION).trim();
    }
    function updatePlaylistPlayerLabel(b: { options: string }, value: string) {
        b.options = setConfigOptionValue(b.options, MEDIA_PLAYLIST_PLAYER_LABEL_OPTION, value.trim());
    }
    function mediaPlaylistSupportingText(b: { entity?: string; options?: string; type: string; sensor: string }): string {
        const mode = additionalSupportingMode(b);
        if (mode === "player") {
            return playlistPlayerLabel(b).replace(/\s+/g, " ") ||
                titleFromMediaIdentifier((b.entity || "").replace(/^media_player\./, "")) || "—";
        }
        if (mode === "media_type") {
            const type = mediaPlaylistContentType(b).trim();
            return mediaPlaylistContentTypeOptions().find(([id]: string[]) => id === type.toLowerCase())?.[1] ||
                titleFromMediaIdentifier(type);
        }
        if (mode === "source") {
            const id = mediaPlaylistContentId(b).trim();
            const scheme = (id.split(":", 1)[0] ?? "").toLowerCase();
            if (id.includes(":") && scheme !== "http" && scheme !== "https") {
                if (scheme === "media-source") return "Media Source";
                const provider = mediaPlaylistSourceDefinitions.find((entry: {prefix: string}) => entry.prefix === scheme);
                if (provider) return provider.label;
            }
            const urlHost = id.match(/^https?:\/\/([^/?#]+)/i)?.[1]?.toLowerCase();
            if (urlHost === "open.spotify.com") return "Spotify";
            if (urlHost === "music.apple.com") return "Apple Music";
            if (urlHost === "music.youtube.com") return "YouTube Music";
            if (urlHost) return "Web URL";
            return mediaPlaylistPlayerSource(b).trim().replace(/\s+/g, " ") || (id ? "Custom" : "—");
        }
        return "";
    }
    function mediaPlaylistPlayerSource(this: any, b?: any) {
        return configOptionValue(b && b.options, MEDIA_PLAYLIST_PLAYER_SOURCE_OPTION);
    }
    function setMediaPlaylistPlayerSource(this: any, b?: any, value?: any) {
        if (!b)
            return "";
        b.options = setConfigOptionValue(b.options, MEDIA_PLAYLIST_PLAYER_SOURCE_OPTION, value || "");
        b.options = normalizeMediaOptions(b.options, b.sensor, b);
        return b.options;
    }
    return {
        mediaBehaviorSpec,
        mediaCoverArtCardsSupported,
        mediaModeOptionValues,
        mediaDefaultMode,
        mediaEditorMode,
        mediaEditorValidMode,
        mediaNowPlayingControlValues,
        mediaNowPlayingControls,
        mediaStateDisplayModeSupported,
        mediaPlaylistSourceDefinitions,
        mediaPlaylistSourceOptions,
        mediaPlaylistSourceDefinition,
        mediaPlaylistContentIdPlaceholder,
        parseMediaPlaylistContentId,
        buildMediaPlaylistContentId,
        mediaPlaylistContentTypeKnown,
        mediaPlaylistContentTypeOptions,
        normalizeMediaVolumeMax,
        normalizeMediaOptions,
        mediaCoverArtDetailsEnabled,
        setMediaCoverArtDetailsEnabled,
        mediaCoverArtSecondaryEntity,
        setMediaCoverArtSecondaryEntity,
        normalizeMediaLabelDisplayMode,
        normalizeMediaNumberDisplayMode,
        mediaControlTabDefinitions,
        mediaControlTabs,
        setMediaControlTabs,
        mediaPowerEntity,
        setMediaPowerEntity,
        mediaVolumeMax,
        setMediaVolumeMax,
        normalizeMediaSpeakerGroupEntity,
        mediaSpeakerGroupEntity,
        setMediaSpeakerGroupEntity,
        mediaLabelDisplayMode,
        setMediaLabelDisplayMode,
        mediaNumberDisplayMode,
        setMediaNumberDisplayMode,
        mediaPlaylistContentId,
        mediaPlaylistContentType,
        setMediaPlaylistContentId,
        setMediaPlaylistContentType,
        playlistPlayerLabel,
        updatePlaylistPlayerLabel,
        mediaPlaylistSupportingText,
        mediaPlaylistPlayerSource,
        setMediaPlaylistPlayerSource,
    };
}

export type ConfigMediaOptionsFeature = ReturnType<typeof createConfigMediaOptionsFeature>;
