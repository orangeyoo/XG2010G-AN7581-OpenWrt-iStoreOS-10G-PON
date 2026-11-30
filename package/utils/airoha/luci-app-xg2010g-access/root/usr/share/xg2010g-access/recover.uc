'use strict';
import { recover } from 'xg2010g.access_storage';
/* Runs before network init. Interrupted multi-file persistence is restored,
 * never silently accepted as an applied transaction. No credentials logged. */
if (!recover()) { warn('xg2010g-access: pending journal recovery failed; inspect root-only backup before network use\n'); exit(1); }
