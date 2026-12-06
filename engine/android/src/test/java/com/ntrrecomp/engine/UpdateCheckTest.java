package com.ntrrecomp.engine;

import org.junit.Test;

import static org.junit.Assert.*;

public class UpdateCheckTest {
    private static final String SAMPLE_JSON = "["
            + "{\"tag_name\":\"v0.9.0-draft\",\"draft\":true,\"prerelease\":false,\"body\":\"versionCode: 900\",\"assets\":[{\"name\":\"Game.apk\",\"browser_download_url\":\"https://example.invalid/draft.apk\"}]},"
            + "{\"tag_name\":\"v0.8.0-rc1\",\"draft\":false,\"prerelease\":true,\"body\":\"versionCode: 800\",\"assets\":[{\"name\":\"Game.apk\",\"browser_download_url\":\"https://example.invalid/rc.apk\"}]},"
            + "{\"tag_name\":\"other-v0.7.0\",\"draft\":false,\"prerelease\":false,\"body\":\"versionCode: 700\",\"assets\":[{\"name\":\"Other.apk\",\"browser_download_url\":\"https://example.invalid/other.apk\"}]},"
            + "{\"tag_name\":\"v0.6.0\",\"draft\":false,\"prerelease\":false,\"body\":\"notes\\nversionCode: 600\\n\",\"assets\":[{\"name\":\"Game.apk\",\"browser_download_url\":\"https://example.invalid/game.apk\"}]}"
            + "]";

    @Test
    public void stableSkipsDraftsPrereleasesAndOtherApks() throws Exception {
        final UpdateCheck.Release r = UpdateCheck.findRelease(SAMPLE_JSON, "Game.apk", false);
        assertNotNull(r);
        assertEquals(600L, r.code);
        assertEquals("v0.6.0", r.tag);
        assertEquals("https://example.invalid/game.apk", r.url);
    }

    @Test
    public void prereleaseBuildAcceptsPrerelease() throws Exception {
        final UpdateCheck.Release r = UpdateCheck.findRelease(SAMPLE_JSON, "Game.apk", true);
        assertNotNull(r);
        assertEquals(800L, r.code);
        assertEquals("v0.8.0-rc1", r.tag);
    }

    @Test
    public void returnsNullWhenNoMatchingRelease() throws Exception {
        final UpdateCheck.Release r = UpdateCheck.findRelease(SAMPLE_JSON, "Missing.apk", true);
        assertNull(r);
    }

    @Test
    public void filtersByGameTagPrefixAndAllowsLegacyVTags() throws Exception {
        final String multiStream = "["
                + "{\"tag_name\":\"suite-v1.0.0\",\"draft\":false,\"prerelease\":false,\"body\":\"versionCode: 900\",\"assets\":[{\"name\":\"PhantomHourglass.apk\",\"browser_download_url\":\"https://example.invalid/suite.apk\"}]},"
                + "{\"tag_name\":\"st-v0.5.0\",\"draft\":false,\"prerelease\":false,\"body\":\"versionCode: 850\",\"assets\":[{\"name\":\"SpiritTracks.apk\",\"browser_download_url\":\"https://example.invalid/st.apk\"}]},"
                + "{\"tag_name\":\"ph-v0.5.0\",\"draft\":false,\"prerelease\":false,\"body\":\"versionCode: 800\",\"assets\":[{\"name\":\"PhantomHourglass.apk\",\"browser_download_url\":\"https://example.invalid/ph.apk\"}]},"
                + "{\"tag_name\":\"v0.4.7\",\"draft\":false,\"prerelease\":false,\"body\":\"versionCode: 700\",\"assets\":[{\"name\":\"PhantomHourglass.apk\",\"browser_download_url\":\"https://example.invalid/legacy.apk\"}]}"
                + "]";
        final UpdateCheck.Release ph = UpdateCheck.findRelease(multiStream, "PhantomHourglass.apk", "ph-v", false);
        assertNotNull(ph);
        assertEquals("ph-v0.5.0", ph.tag);
        assertEquals(800L, ph.code);

        final UpdateCheck.Release st = UpdateCheck.findRelease(multiStream, "SpiritTracks.apk", "st-v", false);
        assertNotNull(st);
        assertEquals("st-v0.5.0", st.tag);
        assertEquals(850L, st.code);

        assertTrue(UpdateCheck.tagMatches("v0.4.7", "ph-v"));
        assertTrue(UpdateCheck.tagMatches("ph-v0.5.0", "ph-v"));
        assertFalse(UpdateCheck.tagMatches("st-v0.5.0", "ph-v"));
        assertFalse(UpdateCheck.tagMatches("suite-v1.0.0", "ph-v"));

        assertTrue(UpdateCheck.tagMatches("suite-v1.0.0", "suite-v"));
        assertFalse(UpdateCheck.tagMatches("v0.4.7", "suite-v"));
        assertFalse(UpdateCheck.tagMatches("ph-v0.5.0", "suite-v"));
        assertFalse(UpdateCheck.tagMatches("st-v0.5.0", "suite-v"));
    }
}
