# Historical ecology campaign source

The [32-case ecology seed sweep](ecology-seed-sweep.csv) used the specialist
commit `5a189141b718b199badfa704abf5800104ab19e1`. Its changes were later
cherry-picked into the integrated product, which gives them different commit
identities. The small [source bundle](ecology-seed-sweep-source.bundle)
preserves that exact historical source and its ancestry back to the accepted
main commit `fd509bfdd3e1a84e9cf097635d3f25a98a345759`.

From a repository containing that accepted main commit:

```sh
git bundle verify docs/qualification/ecology-seed-sweep-source.bundle
git fetch docs/qualification/ecology-seed-sweep-source.bundle refs/tags/qualification/ecology-seed-sweep-source:refs/tags/qualification/ecology-seed-sweep-source
git worktree add --detach .build/ecology-recorded-source 5a189141b718b199badfa704abf5800104ab19e1
```

The bundle is 41,563 bytes and passed `git bundle verify`. All 32 source
fingerprints in the [original metadata](ecology-seed-sweep-metadata.json) were
also checked against that commit and matched. The metadata records the bundle
SHA-256, prerequisite commit and contained ref.

This archive preserves the module campaign's actual source, budgets and seed
set. The final integrated product campaign has a separate
[report and provenance](PRODUCT_ENDURANCE.md); its results should not be
substituted for these earlier measurements.
