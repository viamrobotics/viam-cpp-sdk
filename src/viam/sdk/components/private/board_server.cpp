#include <viam/sdk/components/private/board_server.hpp>

#include <viam/sdk/common/exception.hpp>
#include <viam/sdk/common/private/service_helper.hpp>
#include <viam/sdk/common/utils.hpp>
#include <viam/sdk/components/board.hpp>
#include <viam/sdk/config/resource.hpp>
#include <viam/sdk/resource/resource_manager.hpp>
#include <viam/sdk/rpc/server.hpp>

namespace viam {
namespace sdk {
namespace impl {

using sdk::from_proto;
using sdk::to_proto;

Board::status from_proto(const viam::component::board::v1::Status& proto) {
    Board::status status;
    for (const auto& analog : proto.analogs()) {
        status.analog_reader_values.emplace(analog.first, analog.second);
    }
    for (const auto& digital : proto.digital_interrupts()) {
        status.digital_interrupt_values.emplace(digital.first, digital.second);
    }
    return status;
}

Board::power_mode from_proto(viam::component::board::v1::PowerMode proto) {
    switch (proto) {
        case viam::component::board::v1::POWER_MODE_NORMAL: {
            return Board::power_mode::normal;
        }
        case viam::component::board::v1::POWER_MODE_OFFLINE_DEEP: {
            return Board::power_mode::offline_deep;
        }
        case viam::component::board::v1::POWER_MODE_UNSPECIFIED:
        default: {
            throw Exception(ErrorCondition::k_not_supported,
                            "Invalid proto board power_mode to decode");
        }
    }
}

BoardServer::BoardServer(std::shared_ptr<ResourceManager> manager)
    : ResourceServer(std::move(manager)) {}

::grpc::Status BoardServer::SetGPIO(::grpc::ServerContext* context,
                                    const ::viam::component::board::v1::SetGPIORequest* request,
                                    ::viam::component::board::v1::SetGPIOResponse*) noexcept {
    return make_service_helper<Board>(
        "BoardServer::SetGPIO", this, context, request)([&](auto& helper, auto& board) {
        board->set_gpio(request->pin(), request->high(), helper.getExtra());
    });
}

::grpc::Status BoardServer::GetGPIO(
    ::grpc::ServerContext* context,
    const ::viam::component::board::v1::GetGPIORequest* request,
    ::viam::component::board::v1::GetGPIOResponse* response) noexcept {
    return make_service_helper<Board>(
        "BoardServer::GetGPIO", this, context, request)([&](auto& helper, auto& board) {
        response->set_high(board->get_gpio(request->pin(), helper.getExtra()));
    });
}

::grpc::Status BoardServer::PWM(::grpc::ServerContext* context,
                                const ::viam::component::board::v1::PWMRequest* request,
                                ::viam::component::board::v1::PWMResponse* response) noexcept {
    return make_service_helper<Board>(
        "BoardServer::PWM", this, context, request)([&](auto& helper, auto& board) {
        response->set_duty_cycle_pct(board->get_pwm_duty_cycle(request->pin(), helper.getExtra()));
    });
}

::grpc::Status BoardServer::SetPWM(::grpc::ServerContext* context,
                                   const ::viam::component::board::v1::SetPWMRequest* request,
                                   ::viam::component::board::v1::SetPWMResponse*) noexcept {
    return make_service_helper<Board>(
        "BoardServer::SetPWM", this, context, request)([&](auto& helper, auto& board) {
        board->set_pwm_duty_cycle(request->pin(), request->duty_cycle_pct(), helper.getExtra());
    });
}

::grpc::Status BoardServer::PWMFrequency(
    ::grpc::ServerContext* context,
    const ::viam::component::board::v1::PWMFrequencyRequest* request,
    ::viam::component::board::v1::PWMFrequencyResponse* response) noexcept {
    return make_service_helper<Board>(
        "BoardServer::PWMFrequency", this, context, request)([&](auto& helper, auto& board) {
        const uint64_t result = board->get_pwm_frequency(request->pin(), helper.getExtra());
        response->set_frequency_hz(result);
    });
}

::grpc::Status BoardServer::SetPWMFrequency(
    ::grpc::ServerContext* context,
    const ::viam::component::board::v1::SetPWMFrequencyRequest* request,
    ::viam::component::board::v1::SetPWMFrequencyResponse*) noexcept {
    return make_service_helper<Board>(
        "BoardServer::SetPWMFrequency", this, context, request)([&](auto& helper, auto& board) {
        board->set_pwm_frequency(request->pin(), request->frequency_hz(), helper.getExtra());
    });
}

::grpc::Status BoardServer::DoCommand(grpc::ServerContext* context,
                                      const viam::common::v1::DoCommandRequest* request,
                                      viam::common::v1::DoCommandResponse* response) noexcept {
    return make_service_helper<Board>(
        "BoardServer::DoCommand", this, context, request)([&](auto&, auto& board) {
        const ProtoStruct result = board->do_command(from_proto(request->command()));
        *response->mutable_result() = to_proto(result);
    });
}

::grpc::Status BoardServer::ReadAnalogReader(
    ::grpc::ServerContext* context,
    const ::viam::component::board::v1::ReadAnalogReaderRequest* request,
    ::viam::component::board::v1::ReadAnalogReaderResponse* response) {
    ServerSpanGuard span_guard{context, "BoardServer::ReadAnalogReader"};

    if (!request) {
        return span_guard.commit(
            ::grpc::Status(::grpc::StatusCode::INVALID_ARGUMENT,
                           "Called [Board::ReadAnalogReader] without a request"));
    };

    const std::shared_ptr<Resource> rb = resource_manager()->resource({API::get<Board>(), "", request->board_name()});
    if (!rb) {
        return span_guard.commit(
            grpc::Status(grpc::UNKNOWN, "resource not found: " + request->board_name()));
    }

    const std::shared_ptr<Board> board = std::dynamic_pointer_cast<Board>(rb);

    ProtoStruct extra;
    if (request->has_extra()) {
        extra = from_proto(request->extra());
    }

    const GrpcContextObserver::Enable enable{*context};
    const Board::analog_response result = board->read_analog(request->analog_reader_name(), extra);
    response->set_value(result.value);
    response->set_min_range(result.min_range);
    response->set_max_range(result.max_range);
    response->set_step_size(result.step_size);

    return span_guard.commit(::grpc::Status());
}

::grpc::Status BoardServer::WriteAnalog(
    ::grpc::ServerContext* context,
    const ::viam::component::board::v1::WriteAnalogRequest* request,
    ::viam::component::board::v1::WriteAnalogResponse*) {
    ServerSpanGuard span_guard{context, "BoardServer::WriteAnalog"};

    if (!request) {
        return span_guard.commit(::grpc::Status(::grpc::StatusCode::INVALID_ARGUMENT,
                                                "Called [Board::WriteAnalog] without a request"));
    };

    const std::shared_ptr<Resource> rb = resource_manager()->resource({API::get<Board>(), "", request->name()});
    if (!rb) {
        return span_guard.commit(
            grpc::Status(grpc::UNKNOWN, "resource not found: " + request->name()));
    }

    const std::shared_ptr<Board> board = std::dynamic_pointer_cast<Board>(rb);

    ProtoStruct extra;
    if (request->has_extra()) {
        extra = from_proto(request->extra());
    }

    const GrpcContextObserver::Enable enable{*context};
    board->write_analog(request->pin(), request->value(), extra);

    return span_guard.commit(::grpc::Status());
}

::grpc::Status BoardServer::GetDigitalInterruptValue(
    ::grpc::ServerContext* context,
    const ::viam::component::board::v1::GetDigitalInterruptValueRequest* request,
    ::viam::component::board::v1::GetDigitalInterruptValueResponse* response) {
    ServerSpanGuard span_guard{context, "BoardServer::GetDigitalInterruptValue"};

    if (!request) {
        return span_guard.commit(
            ::grpc::Status(::grpc::StatusCode::INVALID_ARGUMENT,
                           "Called [Board::GetDigitalInterruptValue] without a request"));
    };

    const std::shared_ptr<Resource> rb = resource_manager()->resource({API::get<Board>(), "", request->board_name()});
    if (!rb) {
        return span_guard.commit(
            grpc::Status(grpc::UNKNOWN, "resource not found: " + request->board_name()));
    }

    const std::shared_ptr<Board> board = std::dynamic_pointer_cast<Board>(rb);

    ProtoStruct extra;
    if (request->has_extra()) {
        extra = from_proto(request->extra());
    }

    const GrpcContextObserver::Enable enable{*context};
    const Board::digital_value result =
        board->read_digital_interrupt(request->digital_interrupt_name(), extra);
    response->set_value(result);

    return span_guard.commit(::grpc::Status());
}

::grpc::Status BoardServer::StreamTicks(
    ::grpc::ServerContext* context,
    const ::viam::component::board::v1::StreamTicksRequest* request,
    ::grpc::ServerWriter<::viam::component::board::v1::StreamTicksResponse>* writer) noexcept {
    return make_service_helper<Board>(
        "BoardServer::StreamTicks", this, context, request)([&](auto& helper, auto& board) {
        const std::vector<std::string> digital_interrupt_names(request->pin_names().begin(),
                                                               request->pin_names().end());
        auto writeTick = [writer, context](Board::Tick&& tick) {
            if (context->IsCancelled()) {
                // send bool to tell the board to stop calling the callback function.
                return false;
            }
            ::viam::component::board::v1::StreamTicksResponse response;
            response.set_pin_name(std::move(tick.pin_name));
            response.set_high(std::move(tick.high));
            response.set_time(std::move(tick.time.count()));
            writer->Write(response);
            return true;
        };
        board->stream_ticks(digital_interrupt_names, writeTick, helper.getExtra());
    });
}

::grpc::Status BoardServer::SetPowerMode(
    ::grpc::ServerContext* context,
    const ::viam::component::board::v1::SetPowerModeRequest* request,
    ::viam::component::board::v1::SetPowerModeResponse*) noexcept {
    return make_service_helper<Board>(
        "BoardServer::SetPowerMode", this, context, request)([&](auto& helper, auto& board) {
        if (request->has_duration()) {
            auto duration = from_proto(request->duration());
            board->set_power_mode(from_proto(request->power_mode()), helper.getExtra(), duration);
        } else {
            board->set_power_mode(from_proto(request->power_mode()), helper.getExtra());
        }
    });
}

::grpc::Status BoardServer::GetGeometries(
    ::grpc::ServerContext* context,
    const ::viam::common::v1::GetGeometriesRequest* request,
    ::viam::common::v1::GetGeometriesResponse* response) noexcept {
    return make_service_helper<Board>(
        "BoardServer::GetGeometries", this, context, request)([&](auto& helper, auto& board) {
        const std::vector<GeometryConfig> geometries = board->get_geometries(helper.getExtra());
        for (const auto& geometry : geometries) {
            *response->mutable_geometries()->Add() = to_proto(geometry);
        }
    });
}

::grpc::Status BoardServer::GetStatus(::grpc::ServerContext* context,
                                      const ::viam::common::v1::GetStatusRequest* request,
                                      ::viam::common::v1::GetStatusResponse* response) noexcept {
    return make_service_helper<Board>(
        "BoardServer::GetStatus", this, context, request)([&](auto&, auto& board) {
        const ProtoStruct result = board->get_status();
        *response->mutable_result() = to_proto(result);
    });
}

}  // namespace impl
}  // namespace sdk
}  // namespace viam
