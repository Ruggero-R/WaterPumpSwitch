# Weekly schedule semantics

The weekly schedule is a repeating set of weekday-anchored periods because
owners configure recurring local routines, not elapsed durations. A period
has an explicit local start and end on the same or immediately following
weekday, includes its start and excludes its end, and must not have zero
duration. Multiple periods are allowed; identical periods are deduplicated,
overlapping periods are interpreted as a union, and Sunday-to-Monday periods
cross the repeating week boundary. Editing one weekday changes only that
day's complete period set; an explicit copy replaces selected weekdays'
sets, and accepted edits are applied after immediate re-evaluation. Activity
follows local wall-clock membership: skipped times do not cause catch-up, and
repeated times are evaluated as local times rather than extended by elapsed
duration. This decision does not determine which device owns the schedule or
how missing/invalid time and other failures are handled.

Manual end-time overrides use the same local wall-clock interpretation. The
selected minute remains the target even if a clock correction skips over it;
the override expires at the first observed local time at or beyond that
target. During a repeated hour, the first occurrence of the selected minute
expires the override. The controller does not use time-zone rules to
normalize the preview or distinguish repeated occurrences.
