/* Reserve the same test addresses at ELF load time on i686 and x86-64.
   NOLOAD reserves virtual space without adding asset-sized data to the binary. */
SECTIONS
{
    .fixture_a 0x18000000 (NOLOAD) : { fixture_a = .; . += 64M; fixture_a_end = .; }
    .fixture_b 0x38000000 (NOLOAD) : { fixture_b = .; . += SIZEOF(.fixture_a); }
}
INSERT AFTER .bss;
