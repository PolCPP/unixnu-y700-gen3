# SPDX-License-Identifier: GPL-2.0-or-later
# TB321FU_PRC, ZUXOS 1.5.10.184_ST_260208. Only the form checked on this branch.
# Sources: https://github.com/PolCPP/unixnu-y700-gen3/issues/1#issuecomment-8286264038
# Wi-Fi layout: https://github.com/8gkgcom/y700-gen3-macos-boe/blob/5a621544ee4a33343a699f8342bfe88380fafe92/radio.py
# Add-on name -> source as in lab/addon-parts.txt, byte count and full SHA-256 after assembly.
WIFI = 'EFI/UniXNU/firmware/Wifi/'
REGDB = WIFI + 'regdb.bin'
BOARD = WIFI + 'board.bin'
ARCHIVE = WIFI + 'board-2.bin'

CN184 = {
    'firmware/gen70900_sqe.fw': ('vendor_a:/firmware/gen70900_sqe.fw', 85364,
                                 'f756bafe5f69a87161c7c53385386374a791861a574c244e845baba677993842'),
    'firmware/gen70900_zap.mbn': ('vendor_a:/firmware/gen70900_zap.mbn', 12088,
                                  '1e1323537a3032be8f30129e67e1e862275395ac57df632a03559537f7de851f'),
    'firmware/gmu_gen70900.bin': ('vendor_a:/firmware/gmu_gen70900.bin', 78588,
                                  '9685f62c42543befcaee68d25355e16bf55cdb0d573bddcc9f6633f59eec3f72'),
    WIFI + 'amss.bin': ('modem_a:/image/kiwi/amss20.bin', 6377536,
                        'bc7b810826ae5ee9f4aa962d4e144720aaf20469951946a0a57b398ca4fdbfc3'),
    ARCHIVE: ('prc-board', 113252,
              'dfa919e01ac344bebc145501199159e7f4a1d84e08a7eb6ea7e27324b3bcd8b5'),
    REGDB: ('modem_a:/image/kiwi/regdb.bin', 24278,
            '4fd934da5a0be3f30694515ddca936568b9e57a9450b357e0ab4fa57f4082806'),
    BOARD: ('modem_a:/image/kiwi/bdwlan_prc_kirby.elf', 88860,
            '51cf071cb73ed722bf9efea81d21e0270846eb65d6d57cd129ccbfab8cabeb27'),
    WIFI + 'm3.bin': ('modem_a:/image/kiwi/phy_ucode20.elf', 299660,
                      '7f269130c3d0a209e5c51f54c3bf40062e582d72242bc99dc73d45f1475ca270'),
    'EFI/UniXNU/firmware/Adsp/adsp.mbn': ('join modem_a:/image/adsp', 24856872,
                                          '2dd9523b95bf04fd72390943c5185a29c99a6b8333451a0ffa8f3034f3f3fe58'),
    'EFI/UniXNU/firmware/Adsp/adsp_dtb.mbn': ('join modem_a:/image/adsp_dtb', 61240,
                                              'd1c3be784403efb4f4e394094f4530b30217e210b845d2c9603de0c3b89d5d08'),
    'EFI/UniXNU/firmware/Adsp/aw88461_tb321fu.bin': ('vendor_a:/firmware/aw882xx_acf.bin', 1792,
                                                     'e68eaaa7978fe5b1f240fe0b3e7d43faccc2d25538b8eeff53c121fef71ae915'),
    'EFI/UniXNU/firmware/Bluetooth/hmtbtfw20.tlv': ('bluetooth_a:/image/hmtbtfw20.tlv', 265528,
                                                    'b4e7f61e7dd090e56811860a7781ff3b0ce8e87cc0480feaab34bf4f614308c5'),
    'EFI/UniXNU/firmware/Bluetooth/hmtnv20.bin': ('bluetooth_a:/image/hmtnv20_Kirby_prc.bin', 9492,
                                                  '513bef77998f239be1ec5e853f1a85f96f52b6d024073685f929a37011e55d4b'),
    'EFI/UniXNU/firmware/Video/vpu33_4v.mbn': ('vendor_a:/firmware/vpu33_4v.mbn', 2339528,
                                               '6634e073130d444dbddb3f1e8b8fcc58b001e1a57695a40d6f05c2c99103a114'),
}
