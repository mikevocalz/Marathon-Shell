#pragma once
/* For MT6357 internal VCN33 only. The caller must have exclusive CONNSYS
 * ownership, confirm the internal regulator configuration before enabling,
 * and quiesce the controller before disabling. No external LDO control. */
int r1_radio_rails(int enable);
