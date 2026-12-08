"""Prepare a fresh Marevo project directory for AppGallery's ad-free Android build."""
import argparse
import json
import re
import shutil
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--version", required=True)
    parser.add_argument("--build", required=True, type=int)
    ads = parser.add_mutually_exclusive_group()
    ads.add_argument("--no-ads", action="store_true", help="Prepare an offline store build without the advertising SDK")
    ads.add_argument("--ad-ids", type=Path, help="JSON with the seven dedicated, approved AppGallery placements")
    args = parser.parse_args()
    source = Path(__file__).resolve().parents[1]
    default_ids = source / "Build/Huawei/ads.json"
    if not args.no_ads and args.ad_ids is None and default_ids.is_file():
        args.ad_ids = default_ids
    unit_ids = {}
    if args.ad_ids:
        unit_ids = json.loads(args.ad_ids.read_text(encoding="utf-8-sig"))
        required = {"AdUnitIdDeathBackpack", "AdUnitIdShopSellBonus", "AdUnitIdDailyDouble",
                    "AdUnitIdSupportAuthor", "AdUnitIdQuestInterstitial", "AdUnitIdBannerShop", "AdUnitIdBannerDeath"}
        if not isinstance(unit_ids, dict) or set(unit_ids) != required:
            parser.error("Provide exactly the seven named AppGallery ad placements.")
        if any(not isinstance(value, str) or not re.fullmatch(r"R-M-[0-9]+-[0-9]+", value)
               or value.startswith("R-M-19754980-") for value in unit_ids.values()) or len(set(unit_ids.values())) != 7:
            parser.error("Expected seven distinct AppGallery IDs. RuStore and demo IDs cannot be used.")
    stage = args.destination.resolve()
    if stage.is_relative_to(source) or source.is_relative_to(stage) or stage.exists():
        parser.error("Choose a new directory outside the project.")
    if args.build < 1 or not re.fullmatch(r"[0-9]+(?:\.[0-9]+)+", args.version):
        parser.error("A positive build number and a numeric version are required.")
    stage.mkdir(parents=True)
    shutil.copy2(source / "ContrarySurvivor.uproject", stage)
    ignore = shutil.ignore_patterns("Intermediate", "Saved", "Binaries", ".vs", "*.pdb")
    for folder in ("Source", "Content", "Config", "Plugins", "Build"):
        shutil.copytree(source / folder, stage / folder, ignore=ignore)

    # UBT omits the Android ad SDK, its auto-init providers and ad mediation from this flavor.
    (stage / "Build/Android/HuaweiAdsMode.txt").write_text("online" if unit_ids else "offline", encoding="ascii")
    config = stage / "Config"
    for filename in ("DefaultEngine.ini", "DefaultGame.ini"):
        path = config / filename
        text = path.read_text(encoding="utf-8-sig")
        text = re.sub(r"(?m)^(?:RewardedAdUnitId|AdUnitId\w*)=.*$",
                      lambda match: (key := match.group().split("=", 1)[0]) + "=" + unit_ids.get(key, ""), text)
        if filename == "DefaultEngine.ini":
            for key, value in (("StoreVersion", str(args.build)), ("VersionDisplayName", args.version),
                               ("ApplicationDisplayName", "Marevo")):
                text, count = re.subn(rf"(?m)^{key}=.*$", f"{key}={value}", text)
                assert count == 1, key
        else:
            section = "[/Script/ContrarySurvivor.ContraryAdSettings]"
            assert text.count(section) == 1
            text = text.replace(section, section + f"\nbAdvertisingEnabled={bool(unit_ids)}")
            for key in ("bBannerShopEnabled", "bBannerDeathEnabled", "bQuestInterstitialEnabled"):
                text, count = re.subn(rf"(?m)^{key}=.*$", f"{key}={bool(unit_ids)}", text)
                assert count == 1, key
        path.write_text(text, encoding="utf-8")
    print(stage / "ContrarySurvivor.uproject")


if __name__ == "__main__":
    main()
