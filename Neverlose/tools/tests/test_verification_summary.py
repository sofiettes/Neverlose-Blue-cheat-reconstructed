"""Reconcile the published counts without loading private reports or packages."""

import unittest
from itertools import product
from math import comb

if __package__:
    from .offline_data import read_report, read_rows
else:
    from offline_data import read_report, read_rows


class VerificationSummary(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = read_report("verification.json")

    def test_package_identity_is_separate_from_image_identity(self):
        matched = []
        rows = read_rows("packages.csv")
        self.assertEqual(len({r["tag"] for r in rows}), 4)
        for row in rows:
            for source in ("local", "github"):
                self.assertRegex(row[f"{source}_zip_sha256"], r"^[0-9a-f]{64}$")
            self.assertLessEqual(row["github_asset_updated_utc"][:10], self.data["as_of"])
            self.assertEqual(int(row["local_image_matches"]), 1)
            self.assertGreater(int(row["local_dll_bytes"]), self.data["reference_bytes"])
            if row["github_zip_sha256"] == row["local_zip_sha256"]:
                self.assertEqual(row["github_zip_bytes"], row["local_zip_bytes"])
                matched.append(row["tag"])
        self.assertEqual(matched, ["v2.0.1-neverlose"])

    def test_repeated_files_and_unreported_flags(self):
        replay = self.data["replays"]
        results = sum(group["copies"] for group in replay["scene_sets"])
        self.assertEqual(
            replay["report_files"] + replay["example_files"] + results, replay["json_files"]
        )
        for name in ("historical_pairing_proven", "external_equivalence"):
            field = replay[name]
            self.assertEqual(field["marked_false"] + field["absent"], replay["distinct_reports"])
        total = replay["pending_and_published"] + replay["pending_missing_and_unpublished"]
        self.assertEqual(total, replay["all_counter_entries"])

    def test_overlapping_scene_sets(self):
        groups = self.data["replays"]["scene_sets"]
        self.assertEqual([row["scenes"] for row in groups], [14, 26, 47])
        self.assertEqual([row["changed_values"] for row in groups], [None, 12, 17])
        for row in groups:
            self.assertEqual(row["accepted"] - row["published"], 1)
            self.assertLessEqual(row["accepted"], row["with_numeric_result"])
            self.assertLessEqual(row["with_numeric_result"], row["scenes"])

    def test_sample_signs_survive_the_rounding_bound(self):
        samples = self.data["animation"]
        self.assertGreater(samples["minimum_relative_gap"], 940 * 6 * 2**-24)
        self.assertGreater(samples["minimum_distance_separation"], 0)
        for unit in ("rows", "pairs"):
            total = samples[f"observed_{unit}"]
            self.assertLess(samples[f"negated_{unit}"], total)
            self.assertLess(samples[f"varying_distances_{unit}"], total)
            self.assertEqual(samples[f"both_choices_{unit}"], 0)

    def test_group_totals_keep_missing_counts_separate(self):
        reports = self.data["core_comparisons"]
        fields = reports["by_check_field"]
        self.assertIsNone(reports["distinct_starts"])
        self.assertNotIn("checks", fields["not_reported"])
        self.assertEqual(fields["spatial_checks"]["groups_matching_start_count"], 0)
        for key in ("files", "groups", "start_occurrences", "direct_occurrences"):
            self.assertEqual(sum(row[key] for row in fields.values()), reports[key])

    def test_two_independent_partitions_of_the_export_offsets(self):
        core = self.data["core_exports"]
        files = core["exports"].values()
        distinct = core["distinct_offsets"]
        self.assertEqual(sum(x["rows"] for x in files) - core["repeat_rows"], distinct)
        self.assertEqual(
            sum(x["offsets"] for x in files) - core["offsets_in_both_scopes"], distinct
        )
        cited = core["cited_exports"]
        reports = core["reports"].values()
        self.assertEqual(cited["report_pairs"], comb(len(reports), 2))
        self.assertEqual(cited["report_pairs_sharing_offsets"], 0)
        self.assertEqual(sum(r["cited_rows"] for r in reports), cited["distinct_offsets"])
        common = sum(r["in_other_files"] for r in reports)
        self.assertEqual(common, cited["shared_with_other_exports"])
        self.assertEqual(
            cited["distinct_offsets"] + cited["other_export_offsets"] - common, distinct
        )

    def test_selection_repeats_and_unattributed_files(self):
        rows = self.data["core_selections"]
        repeated = rows["row_occurrences"] - rows["distinct_starts"]
        self.assertEqual(repeated, sum(rows["pairwise_intersections"]))
        handoff = rows["handoff"]
        total = handoff["verified_selection_files"]
        self.assertEqual(rows["files"] + rows["excluded"]["unattributed_files"], total)
        self.assertEqual(
            handoff["identical_files"] + handoff["draft_directory_changes_only"], total
        )

    def test_overlap_totals_do_not_identify_a_unique_split(self):
        record = self.data["graph_overlap"]
        sizes = record["group_sizes"]
        direct = record["direct_counts"]
        self.assertEqual(sum(record["earlier_direct_counts"]), record["inferred_prior_direct"])
        shared = record["prior_starts"] + sum(sizes) - record["combined_starts"]
        marked = record["inferred_prior_direct"] + sum(direct) - record["combined_direct"]
        self.assertEqual((shared, marked), (record["shared_starts"], record["shared_direct"]))

        # Assign direct and other starts to the first group. The remainder
        # must fit in the second group in each category independently.
        other = [n - d for n, d in zip(sizes, direct, strict=True)]
        splits = []
        for d, n in product(range(direct[0] + 1), range(other[0] + 1)):
            if 0 <= marked - d <= direct[1] and 0 <= shared - marked - n <= other[1]:
                splits.append((d + n, shared - d - n))
        self.assertEqual(len(splits), record["possible_splits_by_category"])
        self.assertEqual(len(set(splits)), record["possible_splits"])
        self.assertEqual(
            splits.count(tuple(record["reported_split"])),
            record["possible_categories_for_reported_split"],
        )

    def test_bundle_reuse(self):
        bundles = self.data["bundles"]
        operations = bundles["operations"].values()
        self.assertEqual(sum(x["distinct_ids"] for x in operations), bundles["distinct_ids"])
        self.assertEqual(sum(x["occurrences"] for x in operations), bundles["record_occurrences"])
        self.assertEqual(sum(bundles["bundle_pairs"].values()), comb(bundles["files"], 2))
        self.assertEqual(bundles["captures"], 0)
        client = self.data["client_studies"]
        self.assertEqual(client["reported_starts"] - client["line_occurrences"], 1)

    def test_crt_inventory_matches_the_published_checkpoint(self):
        crt = self.data["crt"]
        # Two opening rows precede the numbered checkpoints.
        checkpoint = read_rows("../crt-progress/checkpoints.csv")[crt["checkpoint"] + 1]
        excluded = crt["excluded"]
        for unit in ("starts", "bytes"):
            total = sum(row[unit] for row in crt["sources"].values())
            self.assertEqual(total, int(checkpoint[f"total_{unit}"]))
            self.assertEqual(total, crt["locations" if unit == "starts" else "bytes"])
            removed = (
                excluded["infeasible"][unit] + excluded["traps"][unit] - excluded["both"][unit]
            )
            self.assertEqual(removed, excluded["excluded_union"][unit])
