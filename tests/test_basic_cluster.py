import datetime
from dataclasses import dataclass

import pytest

from tests.client import StubProc
from tests.conftest import Device, wait_for
from tests.zcl_consts import (
    ZCL_ATTR_BASIC_APP_VER,
    ZCL_ATTR_BASIC_DATE_CODE,
    ZCL_ATTR_BASIC_DEV_ENABLED,
    ZCL_ATTR_BASIC_DEVICE_CONFIG,
    ZCL_ATTR_BASIC_HW_VER,
    ZCL_ATTR_BASIC_MFR_NAME,
    ZCL_ATTR_BASIC_MODEL_ID,
    ZCL_ATTR_BASIC_MULTI_PRESS_RESET_COUNT,
    ZCL_ATTR_BASIC_POWER_SOURCE,
    ZCL_ATTR_BASIC_STACK_VER,
    ZCL_ATTR_BASIC_STATUS_LED_STATE,
    ZCL_ATTR_BASIC_SW_BUILD_ID,
    ZCL_ATTR_BASIC_ZCL_VER,
    ZCL_ATTR_IDENTIFY_TIME,
    ZCL_CLUSTER_BASIC,
    ZCL_CLUSTER_IDENTIFY,
    ZCL_CMD_IDENTIFY,
)


@dataclass
class AttrValueTestCase:
    name: str
    cluster: int
    attr: int
    expected: str


BASIC_ATTR_TEST_CASES = [
    AttrValueTestCase(
        name="ZCL Version",
        cluster=ZCL_CLUSTER_BASIC,
        attr=ZCL_ATTR_BASIC_ZCL_VER,
        expected="3",
    ),
    AttrValueTestCase(
        name="Application Version",
        cluster=ZCL_CLUSTER_BASIC,
        attr=ZCL_ATTR_BASIC_APP_VER,
        expected="3",
    ),
    AttrValueTestCase(
        name="Stack Version",
        cluster=ZCL_CLUSTER_BASIC,
        attr=ZCL_ATTR_BASIC_STACK_VER,
        expected="2",
    ),
    AttrValueTestCase(
        name="Hardware Version",
        cluster=ZCL_CLUSTER_BASIC,
        attr=ZCL_ATTR_BASIC_HW_VER,
        expected="0",
    ),
    AttrValueTestCase(
        name="Power Source",
        cluster=ZCL_CLUSTER_BASIC,
        attr=ZCL_ATTR_BASIC_POWER_SOURCE,
        expected="1",
    ),
]


@pytest.mark.parametrize("case", BASIC_ATTR_TEST_CASES, ids=lambda case: case.name)
def test_basic_cluster_read_attrs(device: Device, case: AttrValueTestCase):
    assert device.read_zigbee_attr(1, case.cluster, case.attr) == case.expected


def test_basic_cluster_read_manufacturer_and_model(
    device: Device,
    device_config: str,
):
    exp_manu, exp_model = device_config.split(";")[:2]

    assert (
        device.read_zigbee_attr(1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_MFR_NAME)
        == exp_manu
    )
    assert (
        device.read_zigbee_attr(1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_MODEL_ID)
        == exp_model
    )
    assert (
        device.read_zigbee_attr(1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_DEVICE_CONFIG)
        == device_config
    )


def test_basic_cluster_read_date_code(device: Device):
    date_code = device.read_zigbee_attr(1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_DATE_CODE)
    assert datetime.datetime.strptime(date_code, "%Y%m%d")  # dateCode


def test_basic_cluster_read_sw_build_id(device: Device):
    assert device.read_zigbee_attr(
        1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_SW_BUILD_ID
    ).startswith("0.0.0")


def test_network_led_control(device: Device) -> None:
    with StubProc(device_config="A;B;LB0;") as proc:
        device = Device(proc)
        device.write_zigbee_attr(
            1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_STATUS_LED_STATE, "1"
        )
        wait_for(lambda: device.get_gpio("B0", refresh=True), 1.0)

        device.write_zigbee_attr(
            1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_STATUS_LED_STATE, "0"
        )
        wait_for(lambda: not device.get_gpio("B0", refresh=True), 1.0)


@pytest.mark.parametrize("state", ["0", "1"], ids=lambda s: f"led_state={s}")
def test_network_led_preserved_via_nvm_control(device: Device, state: str) -> None:
    with StubProc(device_config="A;B;LB0;") as proc:
        device = Device(proc)
        device.write_zigbee_attr(
            1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_STATUS_LED_STATE, state
        )

    with StubProc(device_config="A;B;LB0;") as proc:
        device = Device(proc)
        assert (
            device.read_zigbee_attr(
                1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_STATUS_LED_STATE
            )
            == state
        )
        assert device.get_gpio("B0", refresh=True) == (state == "1")


def test_multi_press_reset_count_default(device: Device) -> None:
    assert (
        device.read_zigbee_attr(
            1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_MULTI_PRESS_RESET_COUNT
        )
        == "10"
    )


def test_multi_press_reset_count_preserved_via_nvm() -> None:
    with StubProc(device_config="A;B;SA0u;RB0;") as proc:
        device = Device(proc)
        device.write_zigbee_attr(
            1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_MULTI_PRESS_RESET_COUNT, "5"
        )

    with StubProc(device_config="A;B;SA0u;RB0;") as proc:
        device = Device(proc)
        assert (
            device.read_zigbee_attr(
                1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_MULTI_PRESS_RESET_COUNT
            )
            == "5"
        )


def test_device_config_write_schedules_reset(tmp_path):
    # simple config will be written to NV and cause reset
    with StubProc(device_config="A;B;SA0u;RB0;") as proc:
        device = Device(proc)
        device.write_zigbee_attr(
            1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_DEVICE_CONFIG, "C;D;"
        )
        device.step_time(300)  # Device reboots after small delay
        assert proc.wait_for_exit(1.0)

    with StubProc() as proc:
        device = Device(proc)
        assert (
            device.read_zigbee_attr(1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_DEVICE_CONFIG)
            == "C;D;"
        )
        assert (
            device.read_zigbee_attr(1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_MFR_NAME)
            == "C"
        )
        assert (
            device.read_zigbee_attr(1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_MODEL_ID)
            == "D"
        )


def test_child_lock_device_enable_blocks_buttons_and_persists() -> None:
    cfg = "A;B;SA0u;RB0;MR;"
    try:
        with StubProc(device_config=cfg) as proc:
            dev = Device(proc)
            assert dev.read_zigbee_attr(1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_DEV_ENABLED) == "1"
            dev.write_zigbee_attr(1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_DEV_ENABLED, "0")

            # Physical button must NOT toggle relay while child-locked
            dev.click_button("A0")
            assert dev.zcl_relay_get(2) == "0"

            # Remote ZCL control must still work
            dev.zcl_relay_on(2)
            assert dev.zcl_relay_get(2) == "1"
            dev.zcl_relay_off(2)

        # Persisted across reboot, and 10x emergency reset still works!
        with StubProc(device_config=cfg) as proc:
            dev = Device(proc)
            assert dev.read_zigbee_attr(1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_DEV_ENABLED) == "0"
            dev.click_button("A0")
            assert dev.zcl_relay_get(2) == "0"
            for _ in range(9):
                dev.click_button("A0")
            assert dev.status()["joined"] != "1"
    finally:
        with StubProc(device_config=cfg) as proc:
            dev = Device(proc)
            dev.write_zigbee_attr(1, ZCL_CLUSTER_BASIC, ZCL_ATTR_BASIC_DEV_ENABLED, "1")


def test_identify_cluster_blinks_and_restores_leds() -> None:
    with StubProc(device_config="A;B;SA0u;RB0;IA1;") as proc:
        dev = Device(proc)
        assert not dev.get_gpio("A1", refresh=True)

        # Trigger 2 seconds of Identify
        dev.call_zigbee_cmd(1, ZCL_CLUSTER_IDENTIFY, ZCL_CMD_IDENTIFY, payload=bytes([2, 0]))
        assert dev.read_zigbee_attr(1, ZCL_CLUSTER_IDENTIFY, ZCL_ATTR_IDENTIFY_TIME) == "2"
        assert dev.get_gpio("A1", refresh=True)

        dev.step_time(200)
        assert not dev.get_gpio("A1", refresh=True)
        dev.step_time(200)
        assert dev.get_gpio("A1", refresh=True)

        # Advance past 2s countdown (1s ticks) -> LED returns to steady relay OFF state (0)
        dev.step_time(1000)
        dev.step_time(1000)
        assert dev.read_zigbee_attr(1, ZCL_CLUSTER_IDENTIFY, ZCL_ATTR_IDENTIFY_TIME) == "0"
        assert not dev.get_gpio("A1", refresh=True)
