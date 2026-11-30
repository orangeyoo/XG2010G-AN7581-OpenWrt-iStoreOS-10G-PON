"""XG2010G lan2 (PCIe1 USXGMII) and lan3 (USB1 2500BASE-X) SerDes contracts."""
from pathlib import Path
import unittest

R = Path(__file__).resolve().parents[2]
P = R / 'target/linux/airoha/patches-6.18'


class WiroPortContracts(unittest.TestCase):
    def test_pcie_lanes_taken_from_pcie_controller(self):
        # The SCU clock driver sets PCIC[7:0] = 3 at probe; lan2 on PCIe1
        # needs it cleared before the PCS selects the XSI mode.
        fix = (P/'747-net-pcs-airoha-an7581-clear-pcie-controller-ownership.patch').read_text()
        self.assertIn('+#define AIROHA_SCU_PCIC\t\t\t\t0x88', fix)
        self.assertIn('+#define   AIROHA_SCU_PCIE_CTRL\t\t\tGENMASK(7, 0)', fix)
        body = fix.split('+++ b/drivers/net/pcs/airoha/pcs-airoha-common.c', 1)[1]
        self.assertLess(body.index('+\tregmap_clear_bits(priv->scu, AIROHA_SCU_PCIC, AIROHA_SCU_PCIE_CTRL);'),
                        body.index('if (index == 0) {'))
        # The hunk sits at the top of an7581_pcs_setup_scu_pcie() (named by
        # 604-01); the build applies it at that exact offset.
        self.assertIn(' {\n \tu32 xsi_sel;\n \n+\t/*\n', body)
        self.assertIn('an7581_pcs_setup_scu_pcie', next(P.glob('604-01-*.patch')).read_text())

    def test_usb1_serdes_selected_for_ethernet(self):
        # lan3 (EN8811H) runs on the USB1 SerDes; SSR3 bit 29 must be cleared
        # for the Ethernet modes and restored for USB.
        fix = (P/'748-phy-airoha-an7581-select-usb-hsgmii-for-ethernet.patch').read_text()
        self.assertIn('+#define AIROHA_SCU_SSR3\t\t\t\t0x94', fix)
        self.assertIn('+#define   AIROHA_SCU_SSUSB_HSGMII_SEL\t\tBIT(29)', fix)
        self.assertIn('+\t\tcase PHY_INTERFACE_MODE_2500BASEX:', fix)
        self.assertIn('+\t\thsgmii_sel = AIROHA_SCU_SSUSB_HSGMII_SEL_USB;', fix)
        self.assertIn('airoha_usb_phy_u3_set_mode(priv, mode, submode)', fix)
        self.assertIn('Signed-off-by: pbs05', fix)

    def test_board_ports_unchanged(self):
        dts = (R/'target/linux/airoha/dts/an7581-gemtek-xg2010g-wiro.dts').read_text()
        self.assertIn('pcs-handle = <&pcie_pcs 1>;', dts)
        self.assertIn('pcs-handle = <&usb_pcs>;', dts)
        self.assertIn('&usb0_phy { status = "okay"; };', dts)
        self.assertIn('&pciephy { status = "disabled"; };', dts)


if __name__ == '__main__':
    unittest.main()
