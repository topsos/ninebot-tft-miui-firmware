SECTIONS {
.ui0 0x34540190 : { *(.text.footer) *(.text.text) *(.rodata.card) }
.ui1 0x3454ba00 : { *(.text.dial) *(.text.speed_glyph) *(.text.ease) }
.ui2 0x3454f2e4 : { *(.text.lamp) *(.text.xh_unbind) }
.ui3 0x3454f7b8 : { *(.text.backdrop) *(.text.arrow) *(.text.charge_number) }
.ui4 0x345512b8 : { *(.text.arc) }
.ui5 0x345515f4 : { *(.rodata.str1.1) *(.text.icon) *(.text.right) }
.ui6 0x34551e9c : { *(.text.xh_frame) *(.text.header) *(.text.scan_view) *(.rodata.mark) *(.text.storage_task) *(.text.receive_soc) *(.text.watts) *(.text.distance) *(.text.fit) *(.text.pair) *(.text.appeared) *(.text.box) *(.text.xh_select) *(.text.xh_accept) *(.text.readback) *(.text.scan_request) *(.text.disc) *(.text.ntm_inputs) *(.text.xh_key) *(.text.measure) *(.text.dimmed) *(.text.sample) *(.text.line) *(.text.power) *(.text.merge_display) *(.text.bind) *(.text.xh_km) *(.text.saved_copy) *(.text.disappeared) *(.text.prefs_crc) *(.text.hill) *(.text.blend) *(.text.xh_same) *(.text.prefs_mask) *(.rodata.tints) *(.rodata.inks) *(.text.sweep) *(.text.charge_distance) *(.rodata.first) *(.text.copy_number) *(.rodata.gears) *(.text.charge_unit) *(.text.charge_ring) *(.rodata.display_options.ambient) *(.text.matches) *(.text.mid) *(.text.left) *(.rodata.display_options.unit) *(.rodata.display_options.horizon) *(.text.prefs_restore) *(.rodata.advance) *(.rodata.range_unknown) }
.ui7 0x34553bac : { *(.text.graph) *(.rodata.display_options.names) }
.ui8 0x345542e8 : { *(.text.cockpit) *(.rodata.edges) *(.text.panel_key) }
.ui9 0x34579bf0 : { *(.text.artwork) *(.text.xh_highlight) }
/DISCARD/ : { *(.ARM.exidx* .ARM.extab* .comment*) }
}
