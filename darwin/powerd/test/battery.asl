/* A battery (80 % of 4800 mAh, discharging at 1200 mA) and an AC adapter for a QEMU machine, to test powerd's ACPI path:  iasl -p bat battery.asl; qemu ... -acpitable file=bat.aml */
DefinitionBlock ("", "SSDT", 2, "PEAROS", "BATT", 0x00001000)
{
    Scope (\_SB)
    {
        Device (ADP1)
        {
            Name (_HID, "ACPI0003")
            Name (_PCL, Package () { \_SB })
            Method (_PSR, 0, NotSerialized) { Return (Zero) }
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
        }
        Device (BAT0)
        {
            Name (_HID, EisaId ("PNP0C0A"))
            Name (_UID, One)
            Name (_PCL, Package () { \_SB })
            Method (_STA, 0, NotSerialized) { Return (0x1F) }
            Method (_BIF, 0, NotSerialized)
            {
                Return (Package (0x0D) { One, 5000, 4800, One, 11400, 500, 250, One, One, "PEAR-BAT", "0001", "LION", "pearOS" })
            }
            Method (_BST, 0, NotSerialized) { Return (Package (0x04) { One, 1200, 3840, 11400 }) }
        }
    }
}
