bool BetaLivery(const char *name)
{
    // Dedicated markings only. Some texture sheets also contain lamps, grilles
    // and body panels, so an alpha channel alone does not identify a decal.
    static const char *const decals[] = {
        "lcpd64", "lcpdbadge64", "lcpdhelv64", "rdtaxi21", "rdtaxi22", "e3taxi21",
        "ambudecals128", "hoodstagcolor64", "lcpd4bit64aback", "lcpdbadge4bit64",
        "mrwhoopdecals64", "mrwhoopdecals128", "mrwongsdecal4bit128", "poldecals128"
    };
    for (const char *decal : decals)
        if (!_stricmp(name, decal))
            return true;
    return false;
}
